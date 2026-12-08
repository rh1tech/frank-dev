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
#include <math.h>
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


/* ---- raster effects (PicoMite V8's FRAMEBUFFER WARPH, WARPV, AFFINE and
 * SPAN, written here afresh): a source picture of the screen's own format
 * (rows of `pitch` bytes) drawn onto the buffer being drawn on, each row,
 * column or pixel from where its own numbers say. A source pixel equal to
 * key is left out (-1: none). `wrap`: off the source's edge comes back from
 * the other side; else it is left out. 8 and 16 bits fast; the others by
 * pixels. ---- */

static inline unsigned src_get(const uint8_t *src, int pitch, int bpp, int x, int y) {
    const uint8_t *row = src + y * pitch;
    switch (bpp) {
        case 8: return row[x];
        case 16: return ((const uint16_t *)row)[x];
        case 4: return (x & 1) ? row[x >> 1] & 15 : row[x >> 1] >> 4;
        case 2: return (row[x >> 2] >> (6 - 2 * (x & 3))) & 3;
        default: return (row[x >> 3] >> (7 - (x & 7))) & 1;
    }
}

static inline int wrapi(int v, int n) {
    v %= n;
    return v < 0 ? v + n : v;
}

/* every row y: the source's row sy[y] (NULL: y; -1: the row left as it is;
 * the source may have more rows than the screen),
 * moved across by dx[y] pixels (NULL: none), wrapping round: a road with
 * curves and hills, parallax layers */
static void fk_gfx_warp_h(const void *src, int pitch, const short *dx, const short *sy, int key) {
    const vid_gfx_t *g = G();
    if (!g || !src) return;
    for (int y = 0; y < g->h; y++) {
        const int r = sy ? sy[y] : y;       /* (the source may be taller than the screen) */
        if (r < 0) continue;
        const int d = dx ? wrapi(dx[y], g->w) : 0;
        const uint8_t *s = (const uint8_t *)src + r * pitch;
        uint8_t *row = g->fb + y * g->pitch;
        if (g->psram) vid_gfx_pace();
        if (g->bpp == 8 && key < 0) {                   /* two copies: the wrap */
            memcpy(row, s + d, (size_t)(g->w - d));
            if (d) memcpy(row + g->w - d, s, (size_t)d);
            continue;
        }
        if (g->bpp == 16 && key < 0) {
            memcpy(row, s + 2 * d, (size_t)(g->w - d) * 2);
            if (d) memcpy(row + 2 * (g->w - d), s, (size_t)d * 2);
            continue;
        }
        for (int x = 0; x < g->w; x++) {
            int sx = x + d;
            if (sx >= g->w) sx -= g->w;
            const unsigned c = src_get(s, 0, g->bpp, sx, 0);
            if ((int)c != key) put(g, x, y, c);
        }
    }
}

/* every column x moved down by dy[x] pixels, wrapping round: water, a flag */
static void fk_gfx_warp_v(const void *src, int pitch, const short *dy, int key) {
    const vid_gfx_t *g = G();
    if (!g || !src || !dy) return;
    for (int y = 0; y < g->h; y++) {
        if (g->psram) vid_gfx_pace();
        uint8_t *row = g->fb + y * g->pitch;
        for (int x = 0; x < g->w; x++) {
            const int sy = wrapi(y - dy[x], g->h);
            const unsigned c = src_get((const uint8_t *)src, pitch, g->bpp, x, sy);
            if ((int)c == key) continue;
            if (g->bpp == 8) row[x] = (uint8_t)c;
            else if (g->bpp == 16) ((uint16_t *)row)[x] = (uint16_t)c;
            else put(g, x, y, c);
        }
    }
}

/* one row from (u, v) on by (du, dv) a pixel, 16.16 source coordinates */
static void span_row(const vid_gfx_t *g, int y, int x0, int x1, const uint8_t *src, int sw, int sh, int pitch,
                     int32_t u, int32_t v, int32_t du, int32_t dv, int key, int wrap) {
    if (y < 0 || y >= g->h) return;
    if (x0 < 0) u += du * -x0, v += dv * -x0, x0 = 0;
    if (x1 > g->w) x1 = g->w;
    uint8_t *row = g->fb + y * g->pitch;
    const bool pow2 = wrap && !(sw & (sw - 1)) && !(sh & (sh - 1));
    for (int x = x0; x < x1; x++, u += du, v += dv) {
        int sx = u >> 16, sy = v >> 16;
        if (pow2) sx &= sw - 1, sy &= sh - 1;
        else if (wrap) sx = wrapi(sx, sw), sy = wrapi(sy, sh);
        else if (sx < 0 || sy < 0 || sx >= sw || sy >= sh) continue;
        const unsigned c = g->bpp == 8 ? src[sy * pitch + sx] : g->bpp == 16 ? ((const uint16_t *)(src + sy * pitch))[sx]
                                                                               : src_get(src, pitch, g->bpp, sx, sy);
        if ((int)c == key) continue;
        if (g->bpp == 8) row[x] = (uint8_t)c;
        else if (g->bpp == 16) ((uint16_t *)row)[x] = (uint16_t)c;
        else put(g, x, y, c);
    }
}

/* the source (sw x sh) turned and zoomed: screen (x, y) shows source
 * (m[0] x + m[1] y + m[2], m[3] x + m[4] y + m[5]), 16.16 numbers */
static void fk_gfx_affine(const void *src, int sw, int sh, int pitch, const int *m, int key, int wrap) {
    const vid_gfx_t *g = G();
    if (!g || !src || !m || sw <= 0 || sh <= 0) return;
    for (int y = 0; y < g->h; y++) {
        if (g->psram) vid_gfx_pace();
        span_row(g, y, 0, g->w, src, sw, sh, pitch, m[1] * y + m[2], m[4] * y + m[5], m[0], m[3], key, wrap);
    }
}

/* the matrix for a picture turned by deg degrees about its point (sx, sy),
 * zoom per mille (1000: its size), that point at the screen's (cx, cy) */
static void fk_gfx_rotozoom(const void *src, int sw, int sh, int pitch, int sx, int sy, int deg, int zoom, int cx, int cy,
                            int key, int wrap) {
    if (zoom <= 0) return;
    const double a = deg * 3.14159265358979 / 180.0, z = 1000.0 / zoom;
    const double c = cos(a) * z, s = sin(a) * z;
    int m[6];
    m[0] = (int)(c * 65536), m[1] = (int)(s * 65536);
    m[3] = (int)(-s * 65536), m[4] = (int)(c * 65536);
    m[2] = (int)((sx - c * cx - s * cy) * 65536), m[5] = (int)((sy + s * cx - c * cy) * 65536);
    fk_gfx_affine(src, sw, sh, pitch, m, key, wrap);
}

/* n rows from y0, each drawn from its own 6 numbers in rows[]: x0, x1 (the
 * screen's part of the row, x1 not drawn), then u, v, du, dv (16.16): a
 * floor in perspective, a window of any shape */
static void fk_gfx_span(const void *src, int sw, int sh, int pitch, int y0, int n, const int *rows, int key, int wrap) {
    const vid_gfx_t *g = G();
    if (!g || !src || !rows || sw <= 0 || sh <= 0) return;
    for (int i = 0; i < n; i++, rows += 6) {
        if (g->psram) vid_gfx_pace();
        span_row(g, y0 + i, rows[0], rows[1], src, sw, sh, pitch, rows[2], rows[3], rows[4], rows[5], key, wrap);
    }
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
    X("fk_gfx_pace", fk_gfx_pace) X("fk_gfx_warp_h", fk_gfx_warp_h) X("fk_gfx_warp_v", fk_gfx_warp_v)
    X("fk_gfx_affine", fk_gfx_affine) X("fk_gfx_rotozoom", fk_gfx_rotozoom) X("fk_gfx_span", fk_gfx_span)
};
#undef X
const unsigned gfx_exports_n = sizeof gfx_exports / sizeof gfx_exports[0];
