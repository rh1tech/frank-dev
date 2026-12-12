/* piano.c: play the keyboard. Two octaves on two rows of keys (Z..M and
 * Q..U with their sharps on S D G H J and 2 3 5 6 7), as many at once as
 * you hold; F1..F4 change the sound. Esc ends. */
#include <fk.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define RATE 32000
#define VOICES 8

/* HID usages of the keys, semitone by semitone from C */
static const unsigned char keys[] = {
    0x1D, 0x16, 0x1B, 0x07, 0x06, 0x19, 0x0A, 0x05, 0x0B, 0x11, 0x0D, 0x10,   /* Z S X D C V G B H N J M */
    0x14, 0x1F, 0x1A, 0x20, 0x08, 0x15, 0x22, 0x17, 0x23, 0x1C, 0x24, 0x18,   /* Q 2 W 3 E R 5 T 6 Y 7 U */
    0x0C};                                                                       /* I: the top C */
#define NKEYS ((int)sizeof keys)
static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

typedef struct { int key, on; unsigned phase, step; int level; } voice_t;
static voice_t v[VOICES];
static int wave = 1;
static short sine[256];

static int sample(voice_t *x) {
    const unsigned p = x->phase >> 24;
    switch (wave) {
        case 0: return sine[p];
        case 1: return p < 128 ? 6000 : -6000;                          /* square */
        case 2: return (int)p * 94 - 12000;                             /* saw */
        default: return (p < 128 ? (int)p : 255 - (int)p) * 188 - 12000; /* triangle */
    }
}

static void draw(void) {
    const int ox = 4, oy = 10, w = 3;
    for (int i = 0; i < NKEYS; i++) {
        const int n = i % 12, black = n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
        int held = 0;
        for (int j = 0; j < VOICES; j++) held |= v[j].on && v[j].key == i;
        const int a = held ? FK_ATTR(FK_BLACK, FK_YELLOW) : black ? FK_ATTR(FK_WHITE, FK_BLACK) : FK_ATTR(FK_BLACK, FK_WHITE);
        fk_text_fill(ox + i * w, oy, w, black ? 6 : 9, ' ', a);
        fk_text_puts(ox + i * w, oy + (black ? 5 : 8), names[n], a);
    }
    static const char *waves[] = {"sine", "square", "saw", "triangle"};
    char t[80];
    snprintf(t, sizeof t, " Sound: %-8s  F1 sine  F2 square  F3 saw  F4 triangle  Esc ends ", waves[wave]);
    fk_text_puts(4, 21, t, FK_ATTR(FK_BLACK, FK_CYAN));
}

int main(void) {
    for (int i = 0; i < 256; i++) sine[i] = (short)(7000 * sin(i * 2 * 3.14159265 / 256));
    fk_text_cursor(0);
    fk_text_clear(FK_ATTR(FK_WHITE, FK_BLUE));
    fk_text_puts(4, 2, "frank-dev piano", FK_ATTR(FK_YELLOW, FK_BLUE));
    fk_text_puts(4, 4, "Z S X D C V G B H N J M   the lower octave", FK_ATTR(FK_WHITE, FK_BLUE));
    fk_text_puts(4, 5, "Q 2 W 3 E R 5 T 6 Y 7 U I the upper one", FK_ATTR(FK_WHITE, FK_BLUE));
    fk_audio_open(RATE);
    draw();
    static short buf[2 * 128];
    for (;;) {
        fk_keyev_t e;
        int changed = 0;
        while (fk_key_event(&e)) {
            if (e.down && e.hid == 0x29) goto out;                       /* Esc */
            if (e.down && e.hid >= 0x3A && e.hid <= 0x3D) wave = e.hid - 0x3A, changed = 1;
            for (int i = 0; i < NKEYS; i++) {
                if (keys[i] != e.hid) continue;
                if (e.down) {
                    int j = 0;                                            /* a free voice, or the quietest */
                    for (int q = 0; q < VOICES; q++) if (!v[q].on && v[q].level < v[j].level) j = q;
                    for (int q = 0; q < VOICES; q++) if (!v[q].on && !v[q].level) { j = q; break; }
                    const double hz = 130.81 * pow(2.0, i / 12.0);       /* from C3 */
                    v[j] = (voice_t){i, 1, 0, (unsigned)(hz * 4294967296.0 / RATE), v[j].level};
                } else {
                    for (int q = 0; q < VOICES; q++) if (v[q].on && v[q].key == i) v[q].on = 0;
                }
                changed = 1;
            }
        }
        if (changed) draw();
        unsigned n = fk_audio_free();
        if (n > 128) n = 128;
        for (unsigned s = 0; s < n; s++) {
            int mix = 0;
            for (int q = 0; q < VOICES; q++) {
                voice_t *x = &v[q];
                if (x->on && x->level < 256) x->level += 8;              /* attack */
                if (!x->on && x->level > 0) x->level -= 1;               /* release */
                if (!x->level) continue;
                mix += sample(x) * x->level >> 9;
                x->phase += x->step;
            }
            if (mix > 32767) mix = 32767;
            if (mix < -32768) mix = -32768;
            buf[2 * s] = buf[2 * s + 1] = (short)mix;
        }
        if (n) fk_audio_write(buf, n);
        else fk_yield();
    }
out:
    fk_text_clear(FK_ATTR(FK_GREY, FK_BLACK));
    return 0;
}
