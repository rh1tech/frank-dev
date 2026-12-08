/*
 * frank-dev — sound files (see media.h) and the sound effects of programs.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A file plays in the background, as PicoMite V8's PLAY MP3 does: its
 * decoder (dr_mp3, dr_flac, dr_wav, or HxCMod for a .mod read whole into
 * PSRAM) runs from sys_poll() a little at a time, ahead into a ring of
 * 44.1 kHz stereo frames in PSRAM; the mixer (api/audio.c, the guard's 10 ms
 * timer) takes from the ring. So it plays while the commander, the IDE or a
 * program goes on, as long as the firmware is called now and then (every
 * library call of a program is). A stop or a pause fades out over 5 ms.
 *
 * The effects (fk_sound_*): a WAV loaded whole, played on one of the mixer's
 * 8 voices with a volume, a pan, a speed and a loop, changed while it plays
 * and stopped with the same fade: PicoMite V8's PLAY MODSAMPLE with LOOP,
 * CHANGE and STOP, for an engine that follows its revs or a car going by.
 */
#include "media.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "api/audio.h"
#include "api/prog.h"
#include "ff.h"
#include "frank/platform.h"
#include "fs/fsx.h"
#include "kbd/kbd.h"
#include "sys/settings.h"
#include "sys/sys.h"
#include "term/term.h"
#include "ui/ui.h"
#include "video/vid.h"
#include "pico/stdlib.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wtype-limits"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DRMP3_MALLOC(n) frank_psram_malloc(n)
#define DRMP3_FREE(p) free(p)
#include "dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DRFLAC_MALLOC(n) frank_psram_malloc(n)
#define DRFLAC_FREE(p) free(p)
#include "dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#define DRWAV_MALLOC(n) frank_psram_malloc(n)
#define DRWAV_FREE(p) free(p)
#include "dr_wav.h"
#pragma GCC diagnostic pop
#include "hxcmod.h"

#define OUT_RATE 44100u
#define RING 65536u                 /* frames, a power of two: 1.5 s */
#define CHUNK 576u                  /* frames decoded at a time */
#define BUDGET_US 6000u             /* of decoding a sys_poll() call */
#define FADE 220u                   /* 5 ms */

enum { F_NONE, F_MP3, F_FLAC, F_WAV, F_MOD };
enum { S_IDLE, S_PLAY, S_PAUSE, S_END };

static struct {
    int fmt;
    volatile int state;
    bool prog;                      /* started by the running program: it stops when that ends */
    FIL f;
    bool f_open;
    drmp3 *mp3;
    drflac *flac;
    drwav *wav;
    modcontext *mod;
    uint8_t *mod_data;
    uint32_t rate, ch;
    uint64_t total;                 /* frames in the file at its rate, 0: not known */
    uint64_t done;                  /* frames decoded, at its rate */
    uint32_t data_start, data_len;  /* MP3: where its frames start, and their bytes (a seek by bytes) */
    uint32_t phase;                 /* 16.16 the resampler's */
    int16_t last[2];                /* the frame before, for the resampler */
    volatile uint32_t head, tail;   /* the ring's frames: written, played */
    volatile uint64_t played;       /* frames played at OUT_RATE */
    volatile int vol;               /* 0..256 */
    volatile uint32_t fade;         /* frames left of a fade out, then fade_to */
    volatile int fade_to;           /* the state after it */
    char name[FSX_PATH];
} M;
static uint32_t *ring;              /* PSRAM */
static int16_t chunk_buf[CHUNK * 2] FRANK_PSRAM_BSS;
static int16_t many[CHUNK * 8] FRANK_PSRAM_BSS;     /* a file of more than two channels: all of them */

/* ---- the file callbacks ---- */
static size_t f_read_cb(void *u, void *buf, size_t n) {
    UINT got = 0;
    return f_read(&M.f, buf, (UINT)n, &got) == FR_OK ? got : 0;
}
static uint8_t f_seek_cb(void *u, int off, int origin) {
    FSIZE_t base = origin == 0 ? 0 : origin == 1 ? f_tell(&M.f) : f_size(&M.f);
    const int64_t to = (int64_t)base + off;
    if (to < 0 || to > (int64_t)f_size(&M.f)) return 0;
    return f_lseek(&M.f, (FSIZE_t)to) == FR_OK;
}
static size_t mp3_read(void *u, void *b, size_t n) { return f_read_cb(u, b, n); }
static drmp3_bool32 mp3_seek(void *u, int o, drmp3_seek_origin g) { return f_seek_cb(u, o, (int)g); }
static drmp3_bool32 mp3_tell(void *u, drmp3_int64 *c) { *c = (drmp3_int64)f_tell(&M.f); return DRMP3_TRUE; }
static size_t flac_read(void *u, void *b, size_t n) { return f_read_cb(u, b, n); }
static drflac_bool32 flac_seek(void *u, int o, drflac_seek_origin g) { return f_seek_cb(u, o, (int)g); }
static drflac_bool32 flac_tell(void *u, drflac_int64 *c) { *c = (drflac_int64)f_tell(&M.f); return DRFLAC_TRUE; }
static size_t wav_read(void *u, void *b, size_t n) { return f_read_cb(u, b, n); }
static drwav_bool32 wav_seek(void *u, int o, drwav_seek_origin g) { return f_seek_cb(u, o, (int)g); }
static drwav_bool32 wav_tell(void *u, drwav_int64 *c) { *c = (drwav_int64)f_tell(&M.f); return DRWAV_TRUE; }

/* ---- the mixer's side (the guard's interrupt) ---- */
static void __not_in_flash_func(mix)(int32_t *lr, unsigned n) {
    if (M.state != S_PLAY && !M.fade) return;
    uint32_t t = M.tail;
    const uint32_t have = M.head - t;
    if (n > have) n = have;
    const int v = M.vol;
    for (unsigned i = 0; i < n; i++) {
        const uint32_t f = ring[t++ & (RING - 1)];
        int g = v;
        if (M.fade) {
            g = v * (int)M.fade / (int)FADE;
            if (--M.fade == 0) {
                M.state = M.fade_to;
                break;
            }
        }
        lr[2 * i] += (int16_t)(f & 0xFFFF) * g >> 8;
        lr[2 * i + 1] += (int16_t)(f >> 16) * g >> 8;
    }
    M.played += t - M.tail;
    M.tail = t;
}

/* ---- decoding (sys_poll) ---- */

static void close_all(void) {
    audio_set_music(NULL);
    if (M.mp3) drmp3_uninit(M.mp3), free(M.mp3), M.mp3 = NULL;
    if (M.flac) drflac_close(M.flac), M.flac = NULL;
    if (M.wav) drwav_uninit(M.wav), free(M.wav), M.wav = NULL;
    if (M.mod) hxcmod_unload(M.mod), free(M.mod), M.mod = NULL;
    if (M.mod_data) free(M.mod_data), M.mod_data = NULL;
    if (M.f_open) f_close(&M.f), M.f_open = false;
    M.fmt = F_NONE;
    M.state = S_IDLE;
}

/* frames at the file's rate into chunk_buf (stereo); 0 at its end */
static unsigned decode(unsigned want) {
    unsigned got = 0;
    static int16_t tmp[CHUNK] FRANK_PSRAM_BSS;     /* a mono file's */
    switch (M.fmt) {
        case F_MP3: got = (unsigned)drmp3_read_pcm_frames_s16(M.mp3, want, M.ch == 1 ? tmp : chunk_buf); break;
        case F_FLAC: {
            if (M.ch <= 2) got = (unsigned)drflac_read_pcm_frames_s16(M.flac, want, M.ch == 1 ? tmp : chunk_buf);
            else {                      /* more channels: the first two */
                const unsigned w = want > CHUNK * 8 / M.ch ? CHUNK * 8 / M.ch : want;
                got = (unsigned)drflac_read_pcm_frames_s16(M.flac, w, many);
                for (unsigned i = 0; i < got; i++) chunk_buf[2 * i] = many[i * M.ch], chunk_buf[2 * i + 1] = many[i * M.ch + 1];
            }
            break;
        }
        case F_WAV: {
            if (M.ch <= 2) got = (unsigned)drwav_read_pcm_frames_s16(M.wav, want, M.ch == 1 ? tmp : chunk_buf);
            else {
                const unsigned w = want > CHUNK * 8 / M.ch ? CHUNK * 8 / M.ch : want;
                got = (unsigned)drwav_read_pcm_frames_s16(M.wav, w, many);
                for (unsigned i = 0; i < got; i++) chunk_buf[2 * i] = many[i * M.ch], chunk_buf[2 * i + 1] = many[i * M.ch + 1];
            }
            break;
        }
        case F_MOD:
            hxcmod_fillbuffer(M.mod, (msample *)chunk_buf, want, NULL);
            got = want;
            break;
    }
    if (M.ch == 1 && M.fmt != F_MOD)
        for (unsigned i = 0; i < got; i++) chunk_buf[2 * i] = chunk_buf[2 * i + 1] = tmp[i];
    return got;
}

static void push(uint32_t f) { ring[M.head++ & (RING - 1)] = f; }

/* the chunk at M.rate into the ring at OUT_RATE: linear between frames */
static void resample(unsigned n) {
    if (M.rate == OUT_RATE) {
        for (unsigned i = 0; i < n; i++) push((uint16_t)chunk_buf[2 * i] | (uint32_t)(uint16_t)chunk_buf[2 * i + 1] << 16);
    } else {
        const uint32_t step = (uint32_t)(((uint64_t)M.rate << 16) / OUT_RATE);
        while ((M.phase >> 16) < n) {
            const unsigned i = M.phase >> 16;
            const int fr = (int)(M.phase & 0xFFFF);
            const int16_t *a = i ? &chunk_buf[2 * (i - 1)] : M.last, *b = &chunk_buf[2 * i];
            const int l = a[0] + ((b[0] - a[0]) * fr >> 16), r = a[1] + ((b[1] - a[1]) * fr >> 16);
            push((uint16_t)l | (uint32_t)(uint16_t)r << 16);
            M.phase += step;
        }
        M.phase -= n << 16;
    }
    if (n) M.last[0] = chunk_buf[2 * (n - 1)], M.last[1] = chunk_buf[2 * (n - 1) + 1];
    M.done += n;
}

void music_service(void) {
    if (M.state != S_PLAY || M.fmt == F_NONE) return;
    const uint32_t t0 = time_us_32();
    while (time_us_32() - t0 < BUDGET_US) {
        /* room for a chunk once resampled (up to 48 kHz: a little more) */
        if (RING - (M.head - M.tail) < CHUNK * 2) break;
        const unsigned n = decode(CHUNK);
        if (!n) {
            if (M.head == M.tail) M.state = S_END, audio_set_music(NULL);
            break;
        }
        resample(n);
    }
}

/* ---- starting and stopping ---- */

static int open_file(const char *path) {
    const char *d = strrchr(path, '.');
    if (!d) return -1;
    if (f_open(&M.f, path, FA_READ) != FR_OK) return -1;
    M.f_open = true;
    if (!strcasecmp(d, ".mp3")) {
        M.mp3 = frank_psram_malloc(sizeof(drmp3));
        if (!M.mp3 || !drmp3_init(M.mp3, mp3_read, mp3_seek, mp3_tell, NULL, NULL, NULL)) {
            free(M.mp3), M.mp3 = NULL;
            return -1;
        }
        M.fmt = F_MP3, M.rate = M.mp3->sampleRate, M.ch = M.mp3->channels;
        M.data_start = (uint32_t)M.mp3->streamStartOffset;
        M.data_len = (uint32_t)(M.mp3->streamLength ? M.mp3->streamLength : f_size(&M.f) - M.data_start);
        if (M.mp3->totalPCMFrameCount != DRMP3_UINT64_MAX) M.total = M.mp3->totalPCMFrameCount;   /* a VBR header's */
        else {                          /* from the size at the first frame's bitrate (exact when constant) */
            uint8_t hdr[4] = {0};
            UINT got = 0;
            const FSIZE_t keep = f_tell(&M.f);
            f_lseek(&M.f, M.data_start);
            f_read(&M.f, hdr, 4, &got);
            f_lseek(&M.f, keep);
            unsigned kbps = got == 4 && hdr[0] == 0xFF ? drmp3_hdr_bitrate_kbps(hdr) : 0;
            if (!kbps) kbps = 128;
            M.total = (uint64_t)M.data_len * 8 / kbps * M.rate / 1000;
        }
    } else if (!strcasecmp(d, ".flac")) {
        M.flac = drflac_open(flac_read, flac_seek, flac_tell, NULL, NULL);
        if (!M.flac) return -1;
        M.fmt = F_FLAC, M.rate = M.flac->sampleRate, M.ch = M.flac->channels, M.total = M.flac->totalPCMFrameCount;
    } else if (!strcasecmp(d, ".wav")) {
        M.wav = frank_psram_malloc(sizeof(drwav));
        if (!M.wav || !drwav_init(M.wav, wav_read, wav_seek, wav_tell, NULL, NULL)) {
            free(M.wav), M.wav = NULL;
            return -1;
        }
        M.fmt = F_WAV, M.rate = M.wav->sampleRate, M.ch = M.wav->channels, M.total = M.wav->totalPCMFrameCount;
    } else if (!strcasecmp(d, ".mod")) {
        const uint32_t n = (uint32_t)f_size(&M.f);
        if (n > 4u * 1024 * 1024 || !(M.mod_data = frank_psram_malloc(n))) return -1;
        UINT got = 0;
        uint8_t *c = frank_sram_malloc(4096);
        bool ok = c != NULL;
        for (uint32_t at = 0; ok && at < n;) {
            const UINT k = n - at < 4096 ? n - at : 4096;
            ok = f_read(&M.f, c, k, &got) == FR_OK && got == k;
            if (ok) memcpy(M.mod_data + at, c, k), at += k;
        }
        free(c);
        M.mod = frank_psram_malloc(sizeof(modcontext));
        if (!ok || !M.mod || !hxcmod_init(M.mod) || !hxcmod_load(M.mod, M.mod_data, (int)n)) return -1;
        hxcmod_setcfg(M.mod, OUT_RATE, 1, 1);
        M.fmt = F_MOD, M.rate = OUT_RATE, M.ch = 2, M.total = 0;
    } else return -1;
    if (!M.rate || !M.ch) return -1;
    return 0;
}

static void stop_now(void) {
    if (M.state == S_PLAY) {            /* faded out, then closed */
        M.fade_to = S_IDLE, M.fade = FADE;
        const uint32_t t0 = time_us_32();
        while (M.fade && time_us_32() - t0 < 50000u) tight_loop_contents();
    }
    close_all();
}

static int play(const char *path, bool prog) {
    stop_now();
    if (!ring && !(ring = frank_psram_malloc(RING * 4))) return -1;
    memset(&M.f, 0, sizeof M.f);
    M.head = M.tail = 0, M.played = 0, M.done = 0, M.phase = 0, M.last[0] = M.last[1] = 0;
    M.fade = 0;
    if (!M.vol) M.vol = 256;
    if (open_file(path)) {
        close_all();
        return -1;
    }
    snprintf(M.name, sizeof M.name, "%s", path);
    M.prog = prog;
    M.state = S_PLAY;
    music_service();                    /* a little ahead before the mixer takes it */
    audio_set_music(mix);
    return 0;
}

static void pause_(bool on) {
    if (on && M.state == S_PLAY) M.fade_to = S_PAUSE, M.fade = FADE;
    else if (!on && M.state == S_PAUSE) M.state = S_PLAY;
}

/* seconds from where it is: the decoder there and the ring emptied */
static void seek(int secs) {
    if (M.fmt == F_NONE || M.fmt == F_MOD) return;
    const int st = M.state;
    M.state = S_PAUSE;
    uint64_t now = M.done - (uint64_t)(M.head - M.tail) * M.rate / OUT_RATE;    /* at the file's rate, as heard */
    int64_t to = (int64_t)now + (int64_t)secs * M.rate;
    if (to < 0) to = 0;
    if (M.total && (uint64_t)to >= M.total) to = M.total ? (int64_t)M.total - 1 : 0;
    bool ok = false;
    if (M.fmt == F_FLAC) ok = drflac_seek_to_pcm_frame(M.flac, (drflac_uint64)to);
    else if (M.fmt == F_WAV) ok = drwav_seek_to_pcm_frame(M.wav, (drwav_uint64)to);
    else if (M.fmt == F_MP3 && M.total) {   /* by bytes, then the decoder starts again there */
        const uint32_t at = M.data_start + (uint32_t)((uint64_t)M.data_len * (uint64_t)to / M.total);
        drmp3_uninit(M.mp3);
        f_lseek(&M.f, at);
        ok = drmp3_init(M.mp3, mp3_read, mp3_seek, mp3_tell, NULL, NULL, NULL);
        if (!ok) {
            close_all();
            return;
        }
    }
    if (ok) {
        M.tail = M.head;
        M.done = (uint64_t)to, M.phase = 0;
        M.played = (uint64_t)to * OUT_RATE / M.rate;
    }
    M.state = st;
}

static uint32_t pos_ms(void) { return M.fmt == F_NONE ? 0 : (uint32_t)(M.played * 1000 / OUT_RATE); }
static uint32_t len_ms(void) { return M.rate ? (uint32_t)(M.total * 1000 / M.rate) : 0; }

bool music_is(const char *path) {
    const char *d = strrchr(path, '.');
    return d && (!strcasecmp(d, ".mp3") || !strcasecmp(d, ".flac") || !strcasecmp(d, ".wav") || !strcasecmp(d, ".mod"));
}

/* the program that started it ended */
void music_prog_end(void) {
    if (M.prog) stop_now();
}

/* ---- the commander's player ---- */

static void fmt_time(char *b, uint32_t ms) { snprintf(b, 12, "%lu:%02lu", (unsigned long)(ms / 60000), (unsigned long)(ms / 1000 % 60)); }

void music_view(const char *path) {
    const int W = vid_cols(), H = vid_rows(), bw = W - 16 > 60 ? 60 : W - 16, bx = (W - bw) / 2, by = H / 2 - 4;
    if (play(path, false)) {
        char m[FSX_PATH + 32];
        snprintf(m, sizeof m, "%s\ncannot be played.", fsx_name(path));
        ui_msg(&UI_ERROR, "Play", m, "OK");
        return;
    }
    static const char *const fmts[] = {"", "MP3", "FLAC", "WAV", "MOD"};
    for (;;) {
        char t1[12], t2[12], line[128];
        fmt_time(t1, pos_ms());
        fmt_time(t2, len_ms());
        scr_fill(bx, by, bw, 8, ' ', 0x1F);
        snprintf(line, sizeof line, " %s ", fsx_name(M.name));
        scr_putsn(bx + 2, by + 1, line, bw - 4, 0x1E, false);
        snprintf(line, sizeof line, "%s, %lu Hz, %s", fmts[M.fmt], (unsigned long)M.rate, M.ch == 1 ? "mono" : "stereo");
        scr_putsn(bx + 2, by + 2, line, bw - 4, 0x17, false);
        snprintf(line, sizeof line, "%s %s / %s   volume %d%%", M.state == S_PAUSE ? "paused " : M.state == S_END ? "ended  " : "playing",
                 t1, M.total ? t2 : "?", M.vol * 100 / 256);
        scr_putsn(bx + 2, by + 3, line, bw - 4, 0x1F, false);
        const int bar = bw - 4, fill = len_ms() ? (int)((uint64_t)pos_ms() * bar / len_ms()) : 0;
        for (int i = 0; i < bar; i++) scr_put(bx + 2 + i, by + 5, i < fill ? 0x2588 : 0x2591, 0x1B);
        scr_putsn(bx + 2, by + 6, "Space pause  ←→ 10 s  + - volume  Tab: in the background  Esc", bw - 4, 0x13, false);
        kbd_key_t k;
        if (!sys_key(&k, 250)) {
            if (M.state == S_END || M.state == S_IDLE) break;
            continue;
        }
        if (k.code == KEY_ESC || k.code == 'q') {
            stop_now();
            break;
        }
        if (k.code == KEY_TAB) break;                   /* it goes on playing */
        if (k.code == ' ') pause_(M.state == S_PLAY);
        else if (k.code == KEY_RIGHT) seek(10);
        else if (k.code == KEY_LEFT) seek(-10);
        else if (k.code == '+' || k.code == '=') M.vol = M.vol + 26 > 256 ? 256 : M.vol + 26;
        else if (k.code == '-') M.vol = M.vol - 26 < 0 ? 0 : M.vol - 26;
    }
    if (M.state == S_END) close_all();
}

/* ---- the shell's play command ---- */

int music_play(const char *path) { return play(path, false); }
void music_stop(void) { stop_now(); }
void music_pause(bool on) { pause_(on); }
/* "playing x.mp3 1:02 / 3:40", or "" when nothing plays */
void music_status(char *buf, int cap) {
    if (M.fmt == F_NONE) {
        buf[0] = 0;
        return;
    }
    char t1[12], t2[12];
    fmt_time(t1, pos_ms());
    fmt_time(t2, len_ms());
    snprintf(buf, (size_t)cap, "%s %s %s / %s", M.state == S_PAUSE ? "paused" : M.state == S_END ? "ended" : "playing",
             fsx_name(M.name), t1, M.total ? t2 : "?");
}

/* ---- programs: fk_music_* and fk_sound_* ---- */

typedef struct {
    int state;                      /* 0 none, 1 playing, 2 paused, 3 ended */
    unsigned pos_ms, len_ms;
} fk_music_t;

static int fk_music_play(const char *path) {
    char full[FSX_PATH];
    extern char prog_cwd[];
    fsx_join(prog_cwd, path, full);
    return play(full, true);
}
static void fk_music_stop(void) { stop_now(); }
static void fk_music_pause(int on) { pause_(on != 0); }
static void fk_music_volume(unsigned v) { M.vol = (int)(v > 100 ? 100 : v) * 256 / 100; }
static int fk_music_info(fk_music_t *s) {
    const int st = M.state == S_PLAY ? 1 : M.state == S_PAUSE ? 2 : M.state == S_END ? 3 : 0;
    if (s) s->state = st, s->pos_ms = pos_ms(), s->len_ms = len_ms();
    return st;
}
static void fk_music_seek(int secs) { seek(secs); }

/* the effects' samples: loaded whole, freed when the program ends */
#define NSOUND 32
static struct {
    int16_t *data;
    uint32_t frames, rate;
    int ch;
} snd[NSOUND];

static int fk_sound_load(const char *path) {
    char full[FSX_PATH];
    extern char prog_cwd[];
    fsx_join(prog_cwd, path, full);
    int id = 0;
    while (id < NSOUND && snd[id].data) id++;
    if (id == NSOUND) return -1;
    /* read whole, then dr_wav from memory */
    FIL f;
    if (f_open(&f, full, FA_READ) != FR_OK) return -1;
    const uint32_t n = (uint32_t)f_size(&f);
    uint8_t *raw = n <= 8u * 1024 * 1024 ? frank_psram_malloc(n) : NULL;
    UINT got = 0;
    bool ok = raw && f_read(&f, raw, n, &got) == FR_OK && got == n;
    f_close(&f);
    unsigned ch = 0, rate = 0;
    drwav_uint64 frames = 0;
    int16_t *pcm = ok ? drwav_open_memory_and_read_pcm_frames_s16(raw, n, &ch, &rate, &frames, NULL) : NULL;
    free(raw);
    if (!pcm || !frames || !rate) {
        free(pcm);
        return -1;
    }
    if (ch > 2) {                       /* the first two */
        for (drwav_uint64 i = 0; i < frames; i++) pcm[2 * i] = pcm[i * ch], pcm[2 * i + 1] = pcm[i * ch + 1];
        ch = 2;
    }
    snd[id].data = pcm, snd[id].frames = (uint32_t)frames, snd[id].rate = rate, snd[id].ch = (int)ch;
    return id;
}

static void fk_sound_free(int id) {
    if (id < 0 || id >= NSOUND || !snd[id].data) return;
    audio_voice_drop_data(snd[id].data);
    free(snd[id].data);
    snd[id].data = NULL;
}

/* the sample each voice plays (for its rate when the speed changes) */
static int8_t voice_snd[8] = {-1, -1, -1, -1, -1, -1, -1, -1};

/* speed in per mille of the recorded one (1000: as it is) */
static int fk_sound_play(int id, int vol, int pan, unsigned speed, int loop) {
    if (id < 0 || id >= NSOUND || !snd[id].data) return -1;
    if (!speed) speed = 1000;
    const int v = audio_voice_start(snd[id].data, snd[id].frames, snd[id].ch,
                                    (uint32_t)((uint64_t)snd[id].rate * speed / 1000), vol, pan, loop != 0);
    if (v >= 0 && v < 8) voice_snd[v] = (int8_t)id;
    return v;
}
/* vol -1, pan -1000, speed 0: kept */
static void fk_sound_change(int voice, int vol, int pan, unsigned speed) {
    uint32_t rate = 0;
    if (speed && voice >= 0 && voice < 8 && voice_snd[voice] >= 0 && snd[voice_snd[voice]].data)
        rate = (uint32_t)((uint64_t)snd[voice_snd[voice]].rate * speed / 1000);
    audio_voice_change(voice, vol, pan, rate);
}
static void fk_sound_stop(int voice) { audio_voice_stop(voice); }
static int fk_sound_playing(int voice) { return audio_voice_playing(voice); }

void sound_prog_end(void) {
    audio_voice_stop(-1);
    for (int i = 0; i < NSOUND; i++) fk_sound_free(i);
}

#define X(n, f) {n, (void *)(f)},
const struct { const char *name; void *addr; } media_exports[] = {
    X("fk_music_play", fk_music_play) X("fk_music_stop", fk_music_stop) X("fk_music_pause", fk_music_pause)
    X("fk_music_volume", fk_music_volume) X("fk_music_info", fk_music_info) X("fk_music_seek", fk_music_seek)
    X("fk_sound_load", fk_sound_load) X("fk_sound_free", fk_sound_free) X("fk_sound_play", fk_sound_play)
    X("fk_sound_change", fk_sound_change) X("fk_sound_stop", fk_sound_stop) X("fk_sound_playing", fk_sound_playing)
};
#undef X
const unsigned media_exports_n = sizeof media_exports / sizeof media_exports[0];
