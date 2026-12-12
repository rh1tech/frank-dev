/* Dangerous Dev: the sound effects, made here the first time the game runs
 * and kept as WAVs in sfx/ (the firmware's mixer plays them). The music is
 * music.c.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "game.h"
#include <sys/stat.h>
#include <unistd.h>

#define RATE 22050
#define SFX_DIR "sfx"
#define SFX_VERSION "sfx/v5"

static int snd_id[SFX_N];

/* ---- making the effects ---- */
static float *B;          /* the effect being made */
static int BN;
static unsigned nz = 22222;
static float frand(void) { nz = nz * 1664525u + 1013904223u; return (float)(nz >> 8) / 8388608.0f - 1.0f; }

enum { SQ, SAW, SIN, TRI, PUL };
static float wave(int w, float ph) {   /* ph 0..1 */
    switch (w) {
        case SQ: return ph < 0.5f ? 1.0f : -1.0f;
        case PUL: return ph < 0.25f ? 1.0f : -1.0f;
        case SAW: return 2.0f * ph - 1.0f;
        case TRI: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
        default: return sinf(ph * 6.2831853f);
    }
}
/* a tone from f0 to f1 (exponentially), with vibrato (hz, depth as a fraction), an
 * attack and a decay to nothing (curve: 1 straight, 2 faster...) */
static void tone(float t0, float dur, float f0, float f1, int w, float vol, float att, float curve, float vhz, float vd) {
    const int a = (int)(t0 * RATE), n = (int)(dur * RATE);
    float ph = 0;
    for (int i = 0; i < n && a + i < BN; i++) {
        const float t = (float)i / n;
        float f = f0 * powf(f1 / f0, t);
        if (vhz > 0) f *= 1.0f + vd * sinf(6.2831853f * vhz * i / RATE);
        ph += f / RATE;
        ph -= (int)ph;
        float e = powf(1.0f - t, curve);
        if (att > 0 && i < att * RATE) e *= i / (att * RATE);
        B[a + i] += wave(w, ph) * vol * e;
    }
}
/* noise through a low pass that sweeps from c0 to c1 (0..1, 1 open) */
static void noise(float t0, float dur, float vol, float c0, float c1, float curve) {
    const int a = (int)(t0 * RATE), n = (int)(dur * RATE);
    float lp = 0;
    for (int i = 0; i < n && a + i < BN; i++) {
        const float t = (float)i / n, c = c0 + (c1 - c0) * t;
        lp += (frand() - lp) * c;
        B[a + i] += lp * vol * powf(1.0f - t, curve) * (c < 0.2f ? 2.5f : 1.0f);
    }
}
static void lowpass(float c) {
    float lp = 0;
    for (int i = 0; i < BN; i++) lp += (B[i] - lp) * c, B[i] = lp;
}

static void make(int id) {
    nz = 1234u + (unsigned)id * 777u;
    switch (id) {
        case SFX_SHOT:
            noise(0, 0.02f, 1.0f, 1.0f, 1.0f, 1);
            noise(0, 0.38f, 1.0f, 0.9f, 0.03f, 2.5f);
            tone(0, 0.22f, 120, 38, SIN, 0.9f, 0.002f, 2, 0, 0);
            break;
        case SFX_PUMP:
            noise(0, 0.03f, 0.8f, 0.6f, 0.3f, 2), tone(0, 0.03f, 300, 200, SQ, 0.15f, 0, 2, 0, 0);
            noise(0.13f, 0.04f, 0.9f, 0.7f, 0.3f, 2), tone(0.13f, 0.04f, 220, 160, SQ, 0.2f, 0, 2, 0, 0);
            break;
        case SFX_SHELL: noise(0, 0.025f, 0.7f, 0.8f, 0.4f, 2), tone(0, 0.03f, 1400, 1100, SQ, 0.12f, 0, 2, 0, 0); break;
        case SFX_EMPTY: noise(0, 0.015f, 0.5f, 0.9f, 0.9f, 2), tone(0, 0.02f, 2500, 2500, SQ, 0.08f, 0, 2, 0, 0); break;
        case SFX_JUMP: tone(0, 0.14f, 240, 560, SQ, 0.25f, 0.005f, 1.5f, 0, 0); break;
        case SFX_LAND: noise(0, 0.07f, 0.8f, 0.12f, 0.05f, 2); break;
        case SFX_PICK:
            tone(0, 0.06f, 988, 988, SQ, 0.25f, 0, 0.5f, 0, 0);
            tone(0.05f, 0.06f, 1319, 1319, SQ, 0.25f, 0, 0.5f, 0, 0);
            tone(0.1f, 0.12f, 1976, 1976, SQ, 0.25f, 0, 1.5f, 0, 0);
            break;
        case SFX_KEYITEM: {
            static const float n[6] = {523, 659, 784, 1047, 1319, 1568};
            for (int i = 0; i < 6; i++) tone(i * 0.06f, 0.1f, n[i], n[i], PUL, 0.22f, 0, 1, 0, 0);
            tone(0.36f, 0.6f, 1047, 1047, TRI, 0.35f, 0.01f, 1.5f, 6, 0.012f);
            tone(0.36f, 0.6f, 1568, 1568, SQ, 0.08f, 0.01f, 2, 6, 0.012f);
            break;
        }
        case SFX_GROAN:
            tone(0, 0.8f, 95, 70, SAW, 0.6f, 0.15f, 1.2f, 5, 0.06f);
            tone(0, 0.8f, 190, 140, SAW, 0.25f, 0.2f, 1.2f, 5.5f, 0.05f);
            noise(0, 0.8f, 0.25f, 0.15f, 0.08f, 1);
            lowpass(0.25f);
            break;
        case SFX_SPLAT: noise(0, 0.18f, 1.0f, 0.4f, 0.05f, 2), tone(0, 0.12f, 320, 70, SIN, 0.7f, 0, 2, 0, 0); break;
        case SFX_ZDIE:
            tone(0, 0.6f, 130, 45, SAW, 0.6f, 0.01f, 1.2f, 7, 0.08f);
            noise(0, 0.25f, 0.9f, 0.5f, 0.05f, 2);
            lowpass(0.3f);
            break;
        case SFX_THROW: {
            const int n = (int)(0.3f * RATE);
            float lp = 0;
            for (int i = 0; i < n; i++) {
                const float t = (float)i / n, c = 0.04f + 0.3f * sinf(t * 3.14159f);
                lp += (frand() - lp) * c;
                B[i] += lp * 1.6f * sinf(t * 3.14159f);
            }
            break;
        }
        case SFX_HURT: tone(0, 0.28f, 520, 170, SQ, 0.35f, 0, 1, 28, 0.1f); break;
        case SFX_PLOP: tone(0, 0.14f, 420, 80, SIN, 0.9f, 0, 1.5f, 0, 0), noise(0, 0.05f, 0.4f, 0.3f, 0.1f, 2); break;
        case SFX_FART: {
            const int n = (int)(0.8f * RATE);
            float ph = 0, f = 75, lp = 0;
            for (int i = 0; i < n; i++) {
                const float t = (float)i / n;
                f += frand() * 3.0f;
                if (f < 45) f = 45;
                if (f > 110) f = 110;
                ph += f / RATE;
                ph -= (int)ph;
                const float am = 0.6f + 0.4f * sinf(6.2831853f * 11 * i / RATE + 2 * sinf(6.2831853f * 3 * i / RATE));
                const float s = wave(SAW, ph) * 0.8f + frand() * 0.35f;
                lp += (s - lp) * 0.18f;
                B[i] += lp * am * (t < 0.05f ? t / 0.05f : 1.0f) * powf(1 - t, 0.6f) * 1.8f;
            }
            break;
        }
        case SFX_CRUNCH: {
            noise(0, 0.4f, 0.9f, 0.7f, 0.2f, 1.5f);
            for (int i = 0; i < BN; i++)
                if (((i / 300) * 7919 % 13) < 5) B[i] *= 0.2f;
            tone(0, 0.2f, 180, 60, SIN, 0.6f, 0, 2, 0, 0);
            break;
        }
        case SFX_DIE: {
            static const float n[6] = {659, 587, 523, 494, 440, 415};
            for (int i = 0; i < 6; i++) tone(i * 0.11f, 0.12f, n[i], n[i], PUL, 0.3f, 0, 0.5f, 0, 0);
            tone(0.66f, 0.6f, 208, 104, SQ, 0.3f, 0, 1.5f, 6, 0.03f);
            break;
        }
        case SFX_DOOR:
            tone(0, 0.5f, 60, 130, SAW, 0.4f, 0.02f, 0.5f, 0, 0);
            lowpass(0.3f);
            noise(0.48f, 0.1f, 0.8f, 0.6f, 0.2f, 2);
            tone(0.48f, 0.2f, 900, 880, SQ, 0.08f, 0, 3, 0, 0);
            break;
        case SFX_CHECK:
            tone(0, 0.7f, 1568, 1568, SIN, 0.5f, 0.002f, 2.5f, 0, 0);
            tone(0.08f, 0.8f, 2093, 2093, SIN, 0.4f, 0.002f, 2.5f, 0, 0);
            tone(0, 0.7f, 3136, 3136, SIN, 0.1f, 0.002f, 4, 0, 0);
            break;
        case SFX_BUZZ: {   /* a loop, 0.5 s: every period fits it */
            const int n = RATE / 2;
            float ph = 0;
            for (int i = 0; i < n; i++) {
                const float t = (float)i / RATE;
                const float f = 210 + 24 * sinf(6.2831853f * 12 * t) + 10 * sinf(6.2831853f * 2 * t);
                ph += f / RATE;
                ph -= (int)ph;
                B[i] = wave(SAW, ph) * (0.6f + 0.4f * sinf(6.2831853f * 40 * t)) * 0.5f;
            }
            lowpass(0.5f);
            break;
        }
        case SFX_RICO: tone(0, 0.14f, 2600, 1700, SIN, 0.35f, 0, 2.5f, 0, 0), noise(0, 0.02f, 0.4f, 1, 1, 2); break;
        case SFX_COFFEE:
            noise(0, 0.25f, 0.6f, 0.05f, 0.4f, 0.8f);
            tone(0.25f, 0.35f, 280, 520, TRI, 0.45f, 0.03f, 1.2f, 5, 0.02f);
            break;
        case SFX_WIN: {
            static const float n[4] = {523, 659, 784, 1047};
            for (int i = 0; i < 4; i++) tone(i * 0.12f, 0.13f, n[i], n[i], PUL, 0.3f, 0, 0.6f, 0, 0);
            tone(0.5f, 0.9f, 784, 784, SQ, 0.12f, 0.01f, 1.5f, 6, 0.01f);
            tone(0.5f, 0.9f, 1047, 1047, SQ, 0.12f, 0.01f, 1.5f, 6, 0.01f);
            tone(0.5f, 0.9f, 1319, 1319, TRI, 0.3f, 0.01f, 1.5f, 6, 0.01f);
            break;
        }
        case SFX_DIVE:   /* a drone's motors screaming down */
            tone(0, 0.55f, 900, 380, SAW, 0.3f, 0.03f, 1, 34, 0.04f);
            tone(0, 0.55f, 1810, 760, SQ, 0.08f, 0.03f, 1, 34, 0.04f);
            lowpass(0.5f);
            break;
        case SFX_CHIRP:   /* a fake chip hops: a little electronic chirp */
            tone(0, 0.05f, 1500, 3200, SQ, 0.2f, 0, 1, 0, 0);
            tone(0.05f, 0.06f, 2400, 1800, SQ, 0.15f, 0, 1.5f, 0, 0);
            break;
        case SFX_STOMP:   /* the superfan's slam */
            tone(0, 0.5f, 90, 30, SIN, 1.0f, 0.002f, 2, 0, 0);
            noise(0, 0.45f, 1.0f, 0.5f, 0.02f, 2);
            noise(0.02f, 0.3f, 0.5f, 0.9f, 0.3f, 3);
            break;
        case SFX_SIZZLE: {   /* into the solder: a hiss that crackles away */
            noise(0, 1.4f, 0.8f, 0.9f, 0.5f, 1.2f);
            for (int i = 0; i < BN; i++)
                if (((i / 180) * 7919 % 11) < 3) B[i] *= 1.8f;
            tone(0, 0.3f, 300, 90, SIN, 0.5f, 0, 2, 0, 0);
            break;
        }
        case SFX_ROAR:   /* "Z0PAAA!" */
            tone(0, 0.9f, 140, 95, SAW, 0.6f, 0.08f, 1.2f, 7, 0.07f);
            tone(0, 0.9f, 211, 140, SAW, 0.35f, 0.1f, 1.2f, 6, 0.06f);
            tone(0, 0.9f, 420, 290, SQ, 0.1f, 0.1f, 1.5f, 6, 0.05f);
            noise(0, 0.9f, 0.4f, 0.3f, 0.1f, 1);
            lowpass(0.35f);
            break;
    }
}
static const float sfx_len[SFX_N] = {
    0.4f, 0.2f, 0.05f, 0.03f, 0.15f, 0.08f, 0.23f, 0.97f, 0.8f, 0.19f, 0.6f, 0.3f, 0.29f, 0.15f, 0.8f, 0.41f, 1.27f, 0.6f,
    0.9f, 0.5f, 0.15f, 0.6f, 1.4f, 0.55f, 0.11f, 0.5f, 0.9f, 1.4f,
};

static void put16(FILE *f, unsigned v) { fputc(v & 255, f), fputc(v >> 8 & 255, f); }
static void put32(FILE *f, unsigned v) { put16(f, v & 0xFFFF), put16(f, v >> 16); }

static int write_wav(const char *path, const float *s, int n) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fwrite("RIFF", 1, 4, f), put32(f, 36 + n * 2), fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16), put16(f, 1), put16(f, 1), put32(f, RATE), put32(f, RATE * 2), put16(f, 2), put16(f, 16);
    fwrite("data", 1, 4, f), put32(f, n * 2);
    short *o = malloc((size_t)n * 2);
    for (int i = 0; i < n; i++) {
        float v = s[i] * 26000.0f;
        o[i] = (short)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
    }
    fwrite(o, 2, (size_t)n, f);
    free(o);
    fclose(f);
    return 0;
}

void snd_init(void (*progress)(int pct)) {
    char p[64];
    const int fresh = access(SFX_VERSION, 0) != 0;
    if (fresh) mkdir(SFX_DIR, 0777);
    for (int i = 0; i < SFX_N; i++) {
        snprintf(p, sizeof p, SFX_DIR "/%02d.wav", i);
        if (fresh || access(p, 0) != 0) {
            if (progress) progress(i * 100 / SFX_N);
            BN = (int)(sfx_len[i] * RATE);
            B = calloc((size_t)BN, sizeof(float));
            make(i);
            float peak = 0;
            for (int k = 0; k < BN; k++) peak = fabsf(B[k]) > peak ? fabsf(B[k]) : peak;
            if (peak > 1.0f)
                for (int k = 0; k < BN; k++) B[k] /= peak;
            write_wav(p, B, BN);
            free(B);
        }
        snd_id[i] = fk_sound_load(p);
    }
    if (fresh) {
        FILE *f = fopen(SFX_VERSION, "w");
        if (f) fputs("Dangerous Dev's sound effects\n", f), fclose(f);
    }
    if (progress) progress(100);
    fk_audio_open(RATE);
}

/* ---- playing them ---- */
int cam_x;
static int pan_of(int x) {
    if (x < 0) return 0;
    int p = (x - cam_x - SW / 2) * 100 / 220;
    return p < -75 ? -75 : p > 75 ? 75 : p;
}
void sfx_vol(int id, int x, int vol) {
    if (id < 0 || id >= SFX_N || snd_id[id] < 0) return;
    if (x >= 0) {   /* quieter further off the screen's middle */
        int d = x - cam_x - SW / 2;
        d = d < 0 ? -d : d;
        if (d > 200) vol = vol * 200 / d;
    }
    fk_sound_play(snd_id[id], vol, pan_of(x), 0, 0);
}
void sfx(int id, int x) { sfx_vol(id, x, 100); }
int sfx_loop(int id, int vol, int pan) { return snd_id[id] < 0 ? -1 : fk_sound_play(snd_id[id], vol, pan, 0, 1); }
void sfx_change(int voice, int vol, int pan) { if (voice >= 0) fk_sound_change(voice, vol, pan, 0); }
void sfx_stop(int voice) { if (voice >= 0) fk_sound_stop(voice); }
