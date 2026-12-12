/*
 * frank-dev — sound for programs: 16-bit stereo at the program's rate,
 * resampled to 44.1 kHz and played on the output chosen (the settings'
 * [audio] output): the I2S DAC, PWM or HDMI (frank_audio).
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
#define __dmb() ((void)0)
#endif

/* VGA (FRANKDEV_VIDEO_VGA): no HDMI output, the analog one alone */
#if FRANKDEV_VIDEO_VGA
#define HDMI_AUDIO 0
#else
#define HDMI_AUDIO 1
#endif

#define OUT_RATE 44100u
static int analog = -1;             /* frank_audio's output, -1: none */
/* HDMI carries the sound: frank_audio chose it, so the video is HDMI, not DVI.
 * (Since frank-sdk's HDMI drivers start in DVI, which has no sound, until
 * frank_audio_init picks HDMI, a ring written otherwise is never emptied:
 * room() went to 0 for good and every sound after it waited for ever.) */
static bool hdmi_live;
static bool driver_up, open_;
static uint32_t step, phase;        /* input frames per output frame, 16.16 */
static int gain = 256;              /* the volume, 8.8 */

/* the output and the volume from the settings (sys/settings.h) */
void audio_apply(void) {
    gain = cfg.volume * 256 / 100;
    /* cfg's numbers are frank-sdk's: auto, I2S, PWM, HDMI (only HDMI carries HDMI sound) */
    const frank_audio_out_t want = (frank_audio_out_t)(cfg.audio_out & 3);
    const int got = driver_up ? frank_audio_switch(want, OUT_RATE) : frank_audio_init(want, OUT_RATE);
    driver_up = true;
    analog = got == FRANK_AUDIO_HDMI ? -1 : got;
#if HDMI_AUDIO
#ifdef FRANK_HOST
    hdmi_live = got == FRANK_AUDIO_HDMI;
#else
    hdmi_live = got == FRANK_AUDIO_HDMI && !frank_video_dvi_forced();
#endif
#else
    hdmi_live = false;
#endif
}

void audio_init(void) { audio_apply(); }

/* the output as people write it: "I2S", "PWM", "PCM5122" (the driver says "i2s") */
const char *audio_output_name(void) {
    if (analog < 0) return hdmi_live ? "HDMI" : "none";
    const char *n = frank_audio_name();
    if (!strcmp(n, "i2s")) return "I2S";
    if (!strcmp(n, "pwm")) return "PWM";
    if (!strcmp(n, "pcm5122")) return "PCM5122";
    if (!strcmp(n, "hdmi")) return "HDMI";
    return n;
}

/* what the outputs take now; with none, what is written is let go */
static unsigned room(void) {
    unsigned r = ~0u;
#if HDMI_AUDIO
    if (hdmi_live) r = frank_hdmi_audio_free();
#endif
    if (analog >= 0) {
        const unsigned a = frank_audio_free();
        if (a < r) r = a;
    }
    return r == ~0u ? 1024u : r;
}

static int16_t scale(int16_t v) { return (int16_t)((v * gain) >> 8); }

/* the buffer, at OUT_RATE, the volume applied: written by the program's
 * calls, emptied by audio_drain(); in PSRAM (CPU access only), as SRAM is
 * what a program's graphics mode needs */
#define PEND 4096u   /* frames, a power of two */
static uint32_t pend[PEND] FRANK_PSRAM_BSS;
static volatile uint32_t pend_head, pend_tail;

static unsigned pend_room(void) { return PEND - (pend_head - pend_tail); }

/* A PicoMite app's sound (app/app.c): its fill(buf, frames) makes FILL_N
 * frames at OUT_RATE at a time, called from here (the guard's interrupt)
 * while the buffer holds less than FILL_AHEAD; held off while it is locked */
#define FILL_N 1024u
#define FILL_AHEAD (3u * FILL_N)
static void (*volatile fill_fn)(int16_t *buf, uint32_t frames);
static volatile bool fill_held;
static uint32_t fill_buf[FILL_N] FRANK_PSRAM_BSS;

static void out(uint32_t *f, unsigned n);
static void __not_in_flash_func(fill_more)(void) {
    void (*fn)(int16_t *, uint32_t) = fill_fn;
    if (!fn || fill_held) return;
    while (pend_head - pend_tail < FILL_AHEAD) {
        fn((int16_t *)fill_buf, FILL_N);
        out(fill_buf, FILL_N);
    }
}

/* ---- the mixer: the music and up to NVOICE sound effects over the stream ---- */

#define NVOICE 8
#define FADE 220u                   /* frames: 5 ms, a stopped sound faded out (PicoMite #169) */
typedef struct {
    const int16_t *data;            /* frames of ch channels */
    uint32_t frames, ch;
    uint32_t pos, step;             /* 16.16 frames: where, and how far an output frame */
    int vol_l, vol_r;               /* 0..256 */
    uint32_t fade;                  /* frames left of the fade, 0: none */
    bool loop;
    volatile bool on;
} voice_t;
static voice_t voice[NVOICE];
static volatile int voices_on;
static void (*volatile music_mix)(int32_t *lr, unsigned n);

void audio_set_music(void (*mix)(int32_t *lr, unsigned n)) { music_mix = mix; }

static void pan_vol(voice_t *v, int vol, int pan) {
    vol = vol < 0 ? 0 : vol > 100 ? 100 : vol;
    pan = pan < -100 ? -100 : pan > 100 ? 100 : pan;
    /* the near side at the full volume, the far one less as the pan goes over */
    v->vol_l = vol * 256 / 100 * (pan > 0 ? 100 - pan : 100) / 100;
    v->vol_r = vol * 256 / 100 * (pan < 0 ? 100 + pan : 100) / 100;
}

int audio_voice_start(const int16_t *data, uint32_t frames, int ch, uint32_t rate, int vol, int pan, bool loop) {
    if (!data || !frames || ch < 1 || ch > 2 || !rate) return -1;
    for (int i = 0; i < NVOICE; i++)
        if (!voice[i].on) {
            voice_t *v = &voice[i];
            v->data = data, v->frames = frames, v->ch = (uint32_t)ch;
            v->pos = 0, v->step = (uint32_t)(((uint64_t)rate << 16) / OUT_RATE);
            v->fade = 0, v->loop = loop;
            pan_vol(v, vol, pan);
            __dmb();
            v->on = true;
            voices_on = 1;
            return i;
        }
    return -1;
}

/* -1 keeps what it was; rate 0 too */
void audio_voice_change(int i, int vol, int pan, uint32_t rate) {
    if (i < 0 || i >= NVOICE || !voice[i].on) return;
    voice_t *v = &voice[i];
    if (vol >= 0 || pan != -1000) {
        const int ov = (v->vol_l > v->vol_r ? v->vol_l : v->vol_r) * 100 / 256;
        const int op = v->vol_l == v->vol_r ? 0 : v->vol_l > v->vol_r ? -(100 - v->vol_r * 100 / (v->vol_l ? v->vol_l : 1))
                                                                     : 100 - v->vol_l * 100 / (v->vol_r ? v->vol_r : 1);
        pan_vol(v, vol >= 0 ? vol : ov, pan != -1000 ? pan : op);
    }
    if (rate) v->step = (uint32_t)(((uint64_t)rate << 16) / OUT_RATE);
}

/* faded out over 5 ms; -1: all of them; a voice that uses `data` (the sample going) at once */
void audio_voice_stop(int i) {
    for (int k = 0; k < NVOICE; k++)
        if ((i < 0 || k == i) && voice[k].on && !voice[k].fade) voice[k].fade = FADE;
}
void audio_voice_drop_data(const void *data) {
    for (int k = 0; k < NVOICE; k++)
        if (voice[k].on && voice[k].data == data) voice[k].on = false;
}
bool audio_voice_playing(int i) { return i >= 0 && i < NVOICE && voice[i].on; }

static void __not_in_flash_func(voices_mix)(int32_t *acc, unsigned n) {
    int any = 0;
    for (int k = 0; k < NVOICE; k++) {
        voice_t *v = &voice[k];
        if (!v->on) continue;
        any = 1;
        const uint32_t end = v->frames << 16;
        for (unsigned i = 0; i < n; i++) {
            if (v->pos >= end) {
                if (!v->loop) { v->on = false; break; }
                v->pos -= end;
            }
            const int16_t *s = &v->data[(v->pos >> 16) * v->ch];
            int l = s[0], r = v->ch == 2 ? s[1] : s[0];
            int vl = v->vol_l, vr = v->vol_r;
            if (v->fade) {
                vl = vl * (int)v->fade / (int)FADE, vr = vr * (int)v->fade / (int)FADE;
                if (--v->fade == 0) { v->on = false; break; }
            }
            acc[2 * i] += l * vl >> 8;
            acc[2 * i + 1] += r * vr >> 8;
            v->pos += v->step;
        }
    }
    voices_on = any;
}

/* as much of the buffer as the outputs take; from the guard's interrupt, and
 * with interrupts off from the program's side. With music or effects playing,
 * as much as the outputs take whatever the buffer holds, mixed over it. */
#define MIXN 128u
void __not_in_flash_func(audio_drain)(void) {
    fill_more();
    uint32_t t = pend_tail;
    unsigned n = pend_head - t, r = room();
    if (music_mix || voices_on) {
        static int32_t acc[2 * MIXN];
        static uint32_t mixed[MIXN];
        while (r) {
            const unsigned k = r < MIXN ? r : MIXN;
            for (unsigned i = 0; i < k; i++) {
                if (n) {
                    const uint32_t f = pend[t++ & (PEND - 1)];
                    n--;
                    acc[2 * i] = (int16_t)(f & 0xFFFF), acc[2 * i + 1] = (int16_t)(f >> 16);
                } else acc[2 * i] = acc[2 * i + 1] = 0;
            }
            /* the music and the effects at the settings' volume (the stream has it already) */
            static int32_t add[2 * MIXN];
            memset(add, 0, sizeof(int32_t) * 2 * k);
            void (*mm)(int32_t *, unsigned) = music_mix;
            if (mm) mm(add, k);
            voices_mix(add, k);
            for (unsigned i = 0; i < k; i++) {
                int32_t l = acc[2 * i] + (add[2 * i] * gain >> 8), rr = acc[2 * i + 1] + (add[2 * i + 1] * gain >> 8);
                l = l < -32768 ? -32768 : l > 32767 ? 32767 : l;
                rr = rr < -32768 ? -32768 : rr > 32767 ? 32767 : rr;
                mixed[i] = (uint16_t)l | (uint32_t)(uint16_t)rr << 16;
            }
            if (HDMI_AUDIO && hdmi_live) frank_hdmi_audio_write(mixed, k);
            if (analog >= 0) frank_audio_write(mixed, k);
            r -= k;
        }
        pend_tail = t;
        return;
    }
    if (n > r) n = r;
    while (n) {
        const unsigned at = t & (PEND - 1), k = n < PEND - at ? n : PEND - at;
        if (HDMI_AUDIO && hdmi_live) frank_hdmi_audio_write(&pend[at], k);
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

static void __not_in_flash_func(put)(uint32_t *f, unsigned n) {
    if (gain != 256)
        for (unsigned i = 0; i < n; i++)
            f[i] = (uint16_t)scale((int16_t)(f[i] & 0xFFFF)) | (uint32_t)(uint16_t)scale((int16_t)(f[i] >> 16)) << 16;
    uint32_t h = pend_head;
    for (unsigned i = 0; i < n; i++) pend[h++ & (PEND - 1)] = f[i];
    pend_head = h;
}

static void __not_in_flash_func(out)(uint32_t *f, unsigned n) {
    put(f, n);
    if (!fill_fn) drain();          /* (an app's fill runs inside audio_drain already) */
}

int audio_fill_start(void (*fill)(int16_t *buf, uint32_t frames)) {
    if (fill_fn || open_) return -2;
    fill_held = false;
    for (int i = 0; i < 2; i++) {   /* the first two before it returns */
        fill((int16_t *)fill_buf, FILL_N);
        put(fill_buf, FILL_N);
    }
    fill_fn = fill;
    drain();
    return (int)OUT_RATE;
}

void audio_fill_stop(void) {
    fill_fn = NULL;
    fill_held = false;
}

void audio_fill_hold(bool on) { fill_held = on; }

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

/* what is still queued ends in a 5 ms fade rather than a click (PicoMite #169) */
static void fade_tail(void) {
#ifndef FRANK_HOST
    const uint32_t st = save_and_disable_interrupts();
#endif
    const uint32_t have = pend_head - pend_tail, n = have < FADE ? have : FADE;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t *f = &pend[(pend_head - n + i) & (PEND - 1)];
        const int g = (int)(n - i);                 /* n .. 1 */
        const int l = (int16_t)(*f & 0xFFFF) * g / (int)n, r = (int16_t)(*f >> 16) * g / (int)n;
        *f = (uint16_t)l | (uint32_t)(uint16_t)r << 16;
    }
#ifndef FRANK_HOST
    restore_interrupts(st);
#endif
}

static void fk_audio_close(void) {
    if (open_) fade_tail();
    open_ = false;
}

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
    if (open_ || fill_fn) fade_tail();
    audio_fill_stop();
    audio_voice_stop(-1);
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
