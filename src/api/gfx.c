/*
 * frank-dev — graphics for programs (<fk.h> fk_gfx_*): the modes of vid.h,
 * double buffering, and drawing on any of them, clipped to the screen.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A colour is a palette index (0..255, as many as the mode has), or BGR555
 * in the 16-bit mode. Drawing goes to the buffer being drawn on: the shown
 * one, or with fk_gfx_double() the hidden one until fk_gfx_flip().
 */
#include <stdlib.h>
#include <string.h>

#include "prog.h"
#include "util/text.h"
#include "video/vid.h"

typedef struct {
    void *fb;
    int w, h, bpp, pitch, psram, doubled;
} fk_gfx_info_t;

static inline const vid_gfx_t *G(void) { return vid_gfx(); }

static inline void put(const vid_gfx_t *g, int x, int y, unsigned c) {
    uint8_t *row = g->fb + y * g->pitch;
    switch (g->bpp) {
        case 8: row[x] = (uint8_t)c; break;
        case 16: ((uint16_t *)row)[x] = (uint16_t)c; break;
        case 4: {
            uint8_t *b = &row[x >> 1];
            *b = (x & 1) ? (uint8_t)((*b & 0xF0) | (c & 15)) : (uint8_t)((*b & 0x0F) | (c & 15) << 4);
            break;
        }
        case 2: {
            uint8_t *b = &row[x >> 2];
            const int sh = 6 - 2 * (x & 3);
            *b = (uint8_t)((*b & ~(3 << sh)) | (c & 3) << sh);
            break;
        }
        default: {
            uint8_t *b = &row[x >> 3];
            const int sh = 7 - (x & 7);
            *b = (uint8_t)((*b & ~(1 << sh)) | (c & 1) << sh);
        }
    }
}

static inline unsigned get(const vid_gfx_t *g, int x, int y) {
    const uint8_t *row = g->fb + y * g->pitch;
    switch (g->bpp) {
        case 8: return row[x];
        case 16: return ((const uint16_t *)row)[x];
        case 4: return (x & 1) ? row[x >> 1] & 15 : row[x >> 1] >> 4;
        case 2: return (row[x >> 2] >> (6 - 2 * (x & 3))) & 3;
        default: return (row[x >> 3] >> (7 - (x & 7))) & 1;
    }
}

/* a byte filled with colour c, for the packed modes */
static uint8_t pattern(const vid_gfx_t *g, unsigned c) {
    switch (g->bpp) {
        case 4: return (uint8_t)((c & 15) * 0x11);
        case 2: return (uint8_t)((c & 3) * 0x55);
        case 1: return (c & 1) ? 0xFF : 0;
        default: return (uint8_t)c;
    }
}

static void hline(const vid_gfx_t *g, int x0, int x1, int y, unsigned c) {
    if (y < 0 || y >= g->h) return;
    if (g->psram) vid_gfx_pace();
    if (x0 > x1) { const int t = x0; x0 = x1; x1 = t; }
    if (x0 < 0) x0 = 0;
    if (x1 >= g->w) x1 = g->w - 1;
    if (x0 > x1) return;
    uint8_t *row = g->fb + y * g->pitch;
    if (g->bpp == 8) { memset(row + x0, (int)c, (size_t)(x1 - x0 + 1)); return; }
    if (g->bpp == 16) { for (int x = x0; x <= x1; x++) ((uint16_t *)row)[x] = (uint16_t)c; return; }
    const int ppb = 8 / g->bpp;               /* pixels a byte */
    int x = x0;
    while (x <= x1 && x % ppb) put(g, x++, y, c);
    const int whole = (x1 + 1 - x) / ppb;
    if (whole > 0) memset(row + x / ppb, pattern(g, c), (size_t)whole), x += whole * ppb;
    while (x <= x1) put(g, x++, y, c);
}

/* ---- the API ---- */

static void *fk_gfx_open(int w, int h, int bpp) { return vid_gfx_open(w, h, bpp) ? vid_gfx()->fb : NULL; }
static void fk_gfx_close(void) { vid_gfx_close(); }
static int fk_gfx_info(fk_gfx_info_t *i) {
    const vid_gfx_t *g = G();
    if (!i) return g != NULL;
    memset(i, 0, sizeof *i);
    if (!g) return 0;
    *i = (fk_gfx_info_t){g->fb, g->w, g->h, g->bpp, g->pitch, g->psram, g->doubled};
    return 1;
}
static void *fk_gfx_double(void) { return vid_gfx_double(); }
static void *fk_gfx_flip(void) {
    void *b = vid_gfx_flip();
    prog_service();
    return b;
}
static void *fk_gfx_buffer(void) { return G() ? G()->fb : NULL; }

static void fk_gfx_clear(int c) {
    const vid_gfx_t *g = G();
    if (!g) return;
    if (g->bpp == 16 || g->psram) { for (int y = 0; y < g->h; y++) hline(g, 0, g->w - 1, y, (unsigned)c); return; }
    memset(g->fb, pattern(g, (unsigned)c), (size_t)g->pitch * g->h);
}

static void fk_gfx_pixel(int x, int y, int c) {
    const vid_gfx_t *g = G();
    if (g && x >= 0 && y >= 0 && x < g->w && y < g->h) put(g, x, y, (unsigned)c);
}

static int fk_gfx_get(int x, int y) {
    const vid_gfx_t *g = G();
    return g && x >= 0 && y >= 0 && x < g->w && y < g->h ? (int)get(g, x, y) : -1;
}

static void fk_gfx_line(int x0, int y0, int x1, int y1, int c) {
    const vid_gfx_t *g = G();
    if (!g) return;
    if (y0 == y1) { hline(g, x0, x1, y0, (unsigned)c); return; }
    const int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int e = dx + dy;
    for (int n = 0; n < 8192; n++) {
        if (x0 >= 0 && y0 >= 0 && x0 < g->w && y0 < g->h) put(g, x0, y0, (unsigned)c);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * e;
        if (e2 >= dy) e += dy, x0 += sx;
        if (e2 <= dx) e += dx, y0 += sy;
    }
}

static void fk_gfx_fill(int x, int y, int w, int h, int c) {
    const vid_gfx_t *g = G();
    if (!g || w <= 0 || h <= 0) return;
    for (int j = y; j < y + h; j++) hline(g, x, x + w - 1, j, (unsigned)c);
}

static void fk_gfx_rect(int x, int y, int w, int h, int c) {
    const vid_gfx_t *g = G();
    if (!g || w <= 0 || h <= 0) return;
    hline(g, x, x + w - 1, y, (unsigned)c);
    hline(g, x, x + w - 1, y + h - 1, (unsigned)c);
    fk_gfx_line(x, y, x, y + h - 1, c);
    fk_gfx_line(x + w - 1, y, x + w - 1, y + h - 1, c);
}

static void circle(int cx, int cy, int r, int c, bool filled) {
    const vid_gfx_t *g = G();
    if (!g || r < 0) return;
    int x = r, y = 0, e = 1 - r;
    while (x >= y) {
        if (filled) {
            hline(g, cx - x, cx + x, cy + y, (unsigned)c), hline(g, cx - x, cx + x, cy - y, (unsigned)c);
            hline(g, cx - y, cx + y, cy + x, (unsigned)c), hline(g, cx - y, cx + y, cy - x, (unsigned)c);
        } else {
            const int px[8] = {cx + x, cx - x, cx + x, cx - x, cx + y, cx - y, cx + y, cx - y};
            const int py[8] = {cy + y, cy + y, cy - y, cy - y, cy + x, cy + x, cy - x, cy - x};
            for (int k = 0; k < 8; k++) fk_gfx_pixel(px[k], py[k], c);
        }
        y++;
        if (e < 0) e += 2 * y + 1;
        else x--, e += 2 * (y - x) + 1;
    }
}
static void fk_gfx_circle(int cx, int cy, int r, int c) { circle(cx, cy, r, c, false); }
static void fk_gfx_disc(int cx, int cy, int r, int c) { circle(cx, cy, r, c, true); }

/* src: one byte a pixel (a colour index; 16-bit mode: two, BGR555), rows of
 * pitch bytes; pixels equal to `key` are left out (-1: none) */
static void fk_gfx_blit(int x, int y, int w, int h, const void *src, int pitch, int key) {
    const vid_gfx_t *g = G();
    if (!g || !src) return;
    const int bpp = g->bpp == 16 ? 2 : 1;
    for (int j = 0; j < h; j++) {
        const int yy = y + j;
        if (yy < 0 || yy >= g->h) continue;
        const uint8_t *s = (const uint8_t *)src + j * pitch;
        if (g->psram) vid_gfx_pace();
        int i0 = 0, i1 = w;
        if (x < 0) i0 = -x;
        if (x + i1 > g->w) i1 = g->w - x;
        if (g->bpp == 8 && key < 0) {
            if (i1 > i0) memcpy(g->fb + yy * g->pitch + x + i0, s + i0, (size_t)(i1 - i0));
            continue;
        }
        for (int i = i0; i < i1; i++) {
            const unsigned c = bpp == 2 ? ((const uint16_t *)s)[i] : s[i];
            if ((int)c != key) put(g, x + i, yy, c);
        }
    }
}

/* the text font (8x16) on the picture: fg, and bg behind it (-1: none); the width drawn */
static int fk_gfx_text(int x, int y, const char *s, int fg, int bg) {
    const vid_gfx_t *g = G();
    if (!g || !s) return 0;
    int n = 0;
    uint32_t cp;
    while ((cp = utf8_next(&s)) != 0) {
        const uint32_t *rows = vid_font_rows(cp);
        for (int r = 0; r < 16; r++) {
            const int yy = y + r;
            if (yy < 0 || yy >= g->h) continue;
            uint32_t bits = rows[r];
            for (int k = 0; k < 8; k++, bits >>= 4) {
                const int xx = x + n * 8 + k;
                if (xx < 0 || xx >= g->w) continue;
                if ((bits & 15) >= 8) put(g, xx, yy, (unsigned)fg);
                else if (bg >= 0) put(g, xx, yy, (unsigned)bg);
            }
        }
        n++;
    }
    return n * 8;
}

static unsigned fk_gfx_palette_get(int i) { return vid_gfx_palette_get(i); }
static void fk_gfx_pace(void) { vid_gfx_pace(); }

/* the old 320x240x8 call: (0, 0) back to text */
static unsigned char *fk_gfx_mode(int w, int h) {
    if (!w && !h) {
        vid_gfx_close();
        return NULL;
    }
    return vid_gfx_open(w, h, 8) ? vid_gfx()->fb : NULL;
}

#define X(n, f) {n, (void *)(f)},
const struct { const char *name; void *addr; } gfx_exports[] = {
    X("fk_gfx_open", fk_gfx_open) X("fk_gfx_close", fk_gfx_close) X("fk_gfx_info", fk_gfx_info)
    X("fk_gfx_double", fk_gfx_double) X("fk_gfx_flip", fk_gfx_flip) X("fk_gfx_buffer", fk_gfx_buffer)
    X("fk_gfx_clear", fk_gfx_clear) X("fk_gfx_pixel", fk_gfx_pixel) X("fk_gfx_get", fk_gfx_get)
    X("fk_gfx_line", fk_gfx_line) X("fk_gfx_rect", fk_gfx_rect) X("fk_gfx_fill", fk_gfx_fill)
    X("fk_gfx_circle", fk_gfx_circle) X("fk_gfx_disc", fk_gfx_disc) X("fk_gfx_blit", fk_gfx_blit)
    X("fk_gfx_text", fk_gfx_text) X("fk_gfx_palette_get", fk_gfx_palette_get) X("fk_gfx_mode", fk_gfx_mode)
    X("fk_gfx_pace", fk_gfx_pace)
};
#undef X
const unsigned gfx_exports_n = sizeof gfx_exports / sizeof gfx_exports[0];
