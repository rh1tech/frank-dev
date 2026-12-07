/*
 * frank-dev — sound for programs: 16-bit stereo at the program's rate,
 * resampled to 44.1 kHz and played on HDMI and on the board's analog output
 * (frank_audio: the I2S DAC or PWM) at once.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Writes go into a 93 ms buffer that the guard's timer (api/guard.c) empties
 * into both outputs every 10 ms, so a program may spend longer on a frame
 * than the outputs' own rings hold (the HDMI ring is 23 ms). A write waits
 * until the buffer has room, so a program that writes its sound as it makes
 * it runs at the sound's pace (an emulator's frames).
 */
#include "audio.h"

#include <string.h>

#include "frank/audio.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "prog.h"
#include "sys/settings.h"
#ifndef FRANK_HOST
#include "hardware/sync.h"
#else
#define __not_in_flash_func(f) f
#endif

#define OUT_RATE 44100u
static int analog = -1;             /* frank_audio's output, -1: none */
static bool driver_up, open_;
static uint32_t step, phase;        /* input frames per output frame, 16.16 */
static int gain = 256;              /* the volume, 8.8 */

/* the output and the volume from the settings (sys/settings.h) */
void audio_apply(void) {
    gain = cfg.volume * 256 / 100;
    const frank_audio_out_t want = cfg.audio_out == 3 ? FRANK_AUDIO_AUTO : (frank_audio_out_t)cfg.audio_out;
    const int got = driver_up ? frank_audio_switch(want, OUT_RATE) : frank_audio_init(want, OUT_RATE);
    driver_up = true;
    analog = got;
    if (analog == FRANK_AUDIO_HDMI || cfg.audio_out == 3) analog = -1;   /* HDMI is written anyway */
}

void audio_init(void) { audio_apply(); }

/* the output as people write it: "I2S", "PWM", "PCM5122" (the driver says "i2s") */
const char *audio_output_name(void) {
    if (analog < 0) return "HDMI only";
    const char *n = frank_audio_name();
    if (!strcmp(n, "i2s")) return "I2S";
    if (!strcmp(n, "pwm")) return "PWM";
    if (!strcmp(n, "pcm5122")) return "PCM5122";
    if (!strcmp(n, "hdmi")) return "HDMI";
    return n;
}

static unsigned room(void) {
    unsigned r = frank_hdmi_audio_free();
    if (analog >= 0) {
        const unsigned a = frank_audio_free();
        if (a < r) r = a;
    }
    return r;
}

static int16_t scale(int16_t v) { return (int16_t)((v * gain) >> 8); }

/* the buffer, at OUT_RATE, the volume applied: written by the program's
 * calls, emptied by audio_drain(); in PSRAM (CPU access only), as SRAM is
 * what a program's graphics mode needs */
#define PEND 4096u   /* frames, a power of two */
static uint32_t pend[PEND] FRANK_PSRAM_BSS;
static volatile uint32_t pend_head, pend_tail;

static unsigned pend_room(void) { return PEND - (pend_head - pend_tail); }

/* as much of the buffer as the outputs take; from the guard's interrupt, and
 * with interrupts off from the program's side */
void __not_in_flash_func(audio_drain)(void) {
    uint32_t t = pend_tail;
    unsigned n = pend_head - t, r = room();
    if (n > r) n = r;
    while (n) {
        const unsigned at = t & (PEND - 1), k = n < PEND - at ? n : PEND - at;
        frank_hdmi_audio_write(&pend[at], k);
        if (analog >= 0) frank_audio_write(&pend[at], k);
        t += k, n -= k;
    }
    pend_tail = t;
}

static void drain(void) {
#ifndef FRANK_HOST
    const uint32_t s = save_and_disable_interrupts();
    audio_drain();
    restore_interrupts(s);
#else
    audio_drain();
#endif
}

static void out(uint32_t *f, unsigned n) {
    if (gain != 256)
        for (unsigned i = 0; i < n; i++)
            f[i] = (uint16_t)scale((int16_t)(f[i] & 0xFFFF)) | (uint32_t)(uint16_t)scale((int16_t)(f[i] >> 16)) << 16;
    uint32_t h = pend_head;
    for (unsigned i = 0; i < n; i++) pend[h++ & (PEND - 1)] = f[i];
    pend_head = h;
    drain();
}

static int fk_audio_open(unsigned rate) {
    if (rate < 1000 || rate > 96000) return -1;
    step = (uint32_t)(((uint64_t)rate << 16) / OUT_RATE);
    phase = 0;
    open_ = true;
    return 0;
}

static unsigned fk_audio_write(const short *lr, unsigned frames) {
    if (!open_ || !frames) return 0;
    const uint32_t *in = (const uint32_t *)lr;   /* left in the low half */
    const uint32_t limit = frames << 16;
    uint32_t buf[64];
    while (phase < limit) {
        unsigned n = 0;
        while (n < 64 && phase < limit) {
            buf[n++] = in[phase >> 16];
            phase += step;
        }
        while (pend_room() < n) {
            drain();
            if (pend_room() < n) prog_service();
        }
        out(buf, n);
    }
    phase -= limit;
    return frames;
}

/* input frames that fit without waiting */
static unsigned fk_audio_free(void) {
    if (!open_) return 0;
    drain();
    return (unsigned)(((uint64_t)pend_room() * step) >> 16);
}

static void fk_audio_close(void) { open_ = false; }

/* the volume for this run, 0..100 (the settings' comes back when it ends) */
static void fk_audio_volume(unsigned v) { gain = (int)(v > 100 ? 100 : v) * 256 / 100; }

/* a square wave, hz for ms (0 Hz: silence), at 22.05 kHz; waits until it is out */
static void fk_beep(unsigned hz, unsigned ms) {
    const unsigned rate = 22050, total = rate * ms / 1000;
    const uint32_t keep_step = step, keep_phase = phase;
    const bool keep_open = open_;
    fk_audio_open(rate);
    short buf[2 * 128];
    unsigned n = 0, t = 0;
    const unsigned half = hz ? rate / (2 * hz) : 0;
    while (n < total) {
        const unsigned k = total - n < 128 ? total - n : 128;
        for (unsigned i = 0; i < k; i++, t++) {
            const short v = !half ? 0 : ((t / (half ? half : 1)) & 1) ? 6000 : -6000;
            buf[2 * i] = buf[2 * i + 1] = v;
        }
        fk_audio_write(buf, k);
        n += k;
    }
    step = keep_step, phase = keep_phase, open_ = keep_open;
}

void audio_prog_end(void) {
    open_ = false;
    gain = cfg.volume * 256 / 100;
}

#define X(n, f) {n, (void *)(f)},
const struct { const char *name; void *addr; } audio_exports[] = {
    X("fk_audio_open", fk_audio_open) X("fk_audio_write", fk_audio_write)
    X("fk_audio_free", fk_audio_free) X("fk_audio_close", fk_audio_close)
    X("fk_audio_volume", fk_audio_volume) X("fk_beep", fk_beep)
};
#undef X
const unsigned audio_exports_n = sizeof audio_exports / sizeof audio_exports[0];
