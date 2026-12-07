/*
 * frank-dev — the sheet (see canvas.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * On the text screen a sheet is cells, like any window (ui.h). Over a
 * program's graphics it is pixels: each cell's glyph comes from the font's
 * rows (vid_font_rows) and goes into the buffer being shown, in the two
 * colours of the program's own palette nearest to the attribute's. In 256
 * colours the sheet borrows the 16 entries the picture uses least, sets them
 * to the text colours, and gives them back when it closes (the picture is
 * frozen meanwhile, a few of its pixels off colour); with 2, 4 or 16 it takes
 * the nearest. The pixels under the sheet come back when it closes.
 */
#include "canvas.h"

#include <stdlib.h>
#include <string.h>

#include "frank/psram.h"
#include "term/term.h"
#include "ui/ui.h"
#include "util/text.h"
#include "video/vid.h"

static int ox, oy, cw, ch;          /* the sheet: origin (cells) and size */
static bool open_, gfx_mode, gfx_psram;
static void *saved;                  /* the cells, or the pixels, under it */
/* over graphics: the sheet's cells (code point, attribute), drawn at cv_present
 * a whole pixel row at a time, the rows of cells that changed only */
#define CV_MAX 1600
#define CV_MAX_W 100
static struct {
    uint32_t cp;
    uint8_t attr;
} sheet[CV_MAX] FRANK_PSRAM_BSS;      /* read by the CPU only */
static uint64_t dirty_rows;
static const vid_gfx_t *g;
static uint8_t *fb;
static uint8_t near16[16];           /* palette index nearest to each PC colour (bpp <= 8) */
static uint8_t far16[16];            /* the one farthest from it: a foreground when both map alike */
static uint16_t rgb16[16];           /* BGR555 of each PC colour (bpp 16) */
static uint8_t borrowed[16];         /* bpp 8: the palette entries taken */
static uint32_t borrowed_rgb[16];    /* and what they were */
static bool borrowing;

int cv_max_cols(void) {
    const vid_gfx_t *gg = vid_gfx();
    return gg ? gg->w / 8 : vid_cols();
}

int cv_max_rows(void) {
    const vid_gfx_t *gg = vid_gfx();
    return gg ? gg->h / VID_FONT_H : vid_rows();
}

bool cv_in_gfx(void) { return vid_gfx() != NULL; }

/* ---- pixels ---- */

static int dist(uint32_t a, uint32_t b) {
    const int dr = (int)((a >> 16) & 255) - (int)((b >> 16) & 255), dg = (int)((a >> 8) & 255) - (int)((b >> 8) & 255),
              db = (int)(a & 255) - (int)(b & 255);
    return dr * dr + dg * dg + db * db;
}

/* 256 colours: the 16 entries least used in the shown picture become the text colours */
static void borrow_palette(void) {
    static uint32_t count[256];
    memset(count, 0, sizeof count);
    for (int py = 0; py < g->h; py++) {
        if (gfx_psram) vid_gfx_pace();
        const uint8_t *line = fb + (size_t)py * (size_t)g->pitch;
        for (int x = 0; x < g->w; x++) count[line[x]]++;
    }
    for (int c = 0; c < 16; c++) {
        int best = -1;
        for (int i = 0; i < 256; i++) {
            bool taken = false;
            for (int k = 0; k < c; k++) taken |= borrowed[k] == i;
            if (!taken && (best < 0 || count[i] < count[best])) best = i;
        }
        borrowed[c] = (uint8_t)best;
        borrowed_rgb[c] = vid_gfx_palette_get(best);
        vid_gfx_palette(best, vid_color(c));
        near16[c] = far16[c] = (uint8_t)best;
    }
    borrowing = true;
}

static void map_colours(void) {
    if (g->bpp == 8) {
        borrow_palette();
        return;
    }
    const int n = g->bpp >= 8 ? 256 : 1 << g->bpp;
    for (int c = 0; c < 16; c++) {
        const uint32_t rgb = vid_color(c);
        rgb16[c] = (uint16_t)(((rgb >> 19) & 31) | ((rgb >> 11) & 31) << 5 | ((rgb >> 3) & 31) << 10);
        int best = 0, bd = 1 << 30, worst = 0, wd = -1;
        for (int i = 0; i < n; i++) {
            const int d = dist(rgb, vid_gfx_palette_get(i));
            if (d < bd) bd = d, best = i;
            if (d > wd) wd = d, worst = i;
        }
        near16[c] = (uint8_t)best, far16[c] = (uint8_t)worst;
    }
}

static size_t row_bytes(void) { return (size_t)cw * 8 * (size_t)g->bpp / 8; }

static uint8_t *row_ptr(int py) { return fb + (size_t)py * (size_t)g->pitch + (size_t)ox * 8 * (size_t)g->bpp / 8; }

static void put_px(uint8_t *line, int X, uint32_t v) {
    const int bpp = g->bpp;
    if (bpp == 16) ((uint16_t *)line)[X] = (uint16_t)v;
    else if (bpp == 8) line[X] = (uint8_t)v;
    else {
        const int per = 8 / bpp, shift = (per - 1 - X % per) * bpp, mask = ((1 << bpp) - 1) << shift;
        uint8_t *b = &line[X / per];
        *b = (uint8_t)((*b & ~mask) | (v << shift));
    }
}

/* one row of cells into the buffer: 16 pixel rows, each paced once */
static void draw_row_px(int y) {
    static uint32_t fgs[CV_MAX_W], bgs[CV_MAX_W];      /* static: the main stack is 4 KB */
    static const uint32_t *glyphs[CV_MAX_W];
    for (int x = 0; x < cw; x++) {
        const uint8_t a = sheet[y * cw + x].attr;
        if (g->bpp == 16) fgs[x] = rgb16[a & 15], bgs[x] = rgb16[a >> 4];
        else {
            fgs[x] = near16[a & 15], bgs[x] = near16[a >> 4];
            if (fgs[x] == bgs[x]) fgs[x] = far16[a >> 4];
        }
        glyphs[x] = vid_font_rows(sheet[y * cw + x].cp);
    }
    for (int r = 0; r < VID_FONT_H; r++) {
        if (gfx_psram) vid_gfx_pace();
        uint8_t *line = fb + (size_t)((oy + y) * VID_FONT_H + r) * (size_t)g->pitch;
        for (int x = 0; x < cw; x++) {
            const uint32_t bits = glyphs[x][r];
            for (int px = 0; px < 8; px++) put_px(line, (ox + x) * 8 + px, ((bits >> (px * 4)) & 15) >= 8 ? fgs[x] : bgs[x]);
        }
    }
}

/* ---- the sheet ---- */

bool cv_open(int w, int h, uint8_t attr) {
    if (open_) return false;
    g = vid_gfx();
    gfx_mode = g != NULL;
    cw = w, ch = h;
    if (gfx_mode) {
        fb = vid_gfx_shown(&gfx_psram);
        if (!fb || w * 8 > g->w || h * VID_FONT_H > g->h || w * h > CV_MAX || w > CV_MAX_W || h > 64) return false;
        ox = (g->w / 8 - w) / 2, oy = (g->h / VID_FONT_H - h) / 2;
        const size_t rb = row_bytes();
        uint8_t *s = malloc(rb * (size_t)h * VID_FONT_H);
        if (!s) return false;
        for (int py = 0; py < h * VID_FONT_H; py++) {
            if (gfx_psram) vid_gfx_pace();
            memcpy(s + (size_t)py * rb, row_ptr(oy * VID_FONT_H + py), rb);
        }
        saved = s;
        map_colours();
    } else {
        if (w > vid_cols() || h > vid_rows()) return false;
        ox = (vid_cols() - w) / 2, oy = (vid_rows() - h) / 2 - 1;
        if (oy < 0) oy = 0;
        /* the window and its shadow (ui_win's shape) */
        const int sw = w + 2, sh = h + 1, cols = vid_cols(), rows = vid_rows();
        uint32_t *s = malloc((size_t)(sw * sh) * sizeof(uint32_t));
        if (!s) return false;
        for (int j = 0; j < sh; j++)
            for (int i = 0; i < sw; i++) {
                const int xx = ox + i, yy = oy + j;
                s[j * sw + i] = xx < cols && yy < rows ? vid_cells()[yy * cols + xx] : 0;
            }
        saved = s;
        ui_shadow(ox, oy, w, h);
        vid_cursor(0, 0, false);
    }
    open_ = true;
    if (gfx_mode) {
        for (int i = 0; i < w * h; i++) sheet[i].cp = 0xFFFFFFFFu;     /* every cell drawn the first time */
        dirty_rows = 0;
    }
    cv_fill(0, 0, w, h, ' ', attr);
    return true;
}

void cv_put(int x, int y, uint32_t cp, uint8_t attr) {
    if (!open_ || x < 0 || y < 0 || x >= cw || y >= ch) return;
    if (gfx_mode) {
        if (sheet[y * cw + x].cp == cp && sheet[y * cw + x].attr == attr) return;
        sheet[y * cw + x].cp = cp, sheet[y * cw + x].attr = attr;
        dirty_rows |= 1ull << y;
    } else {
        scr_put(ox + x, oy + y, cp, attr);
    }
}

int cv_puts(int x, int y, const char *s, uint8_t attr) {
    int n = 0;
    uint32_t cp;
    while ((cp = utf8_next(&s)) != 0) cv_put(x + n++, y, cp, attr);
    return n;
}

void cv_fill(int x, int y, int w, int h, uint32_t cp, uint8_t attr) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) cv_put(x + i, y + j, cp, attr);
}

void cv_frame(uint8_t attr, bool dbl, const char *title) {
    const uint32_t h = dbl ? 0x2550 : 0x2500, v = dbl ? 0x2551 : 0x2502;
    const uint32_t tl = dbl ? 0x2554 : 0x250C, tr = dbl ? 0x2557 : 0x2510, bl = dbl ? 0x255A : 0x2514, br = dbl ? 0x255D : 0x2518;
    cv_fill(1, 0, cw - 2, 1, h, attr);
    cv_fill(1, ch - 1, cw - 2, 1, h, attr);
    cv_fill(0, 1, 1, ch - 2, v, attr);
    cv_fill(cw - 1, 1, 1, ch - 2, v, attr);
    cv_put(0, 0, tl, attr), cv_put(cw - 1, 0, tr, attr), cv_put(0, ch - 1, bl, attr), cv_put(cw - 1, ch - 1, br, attr);
    if (title && *title) {
        const int tl_ = utf8_len(title) + 2, tx = (cw - tl_) / 2;
        cv_put(tx, 0, ' ', attr);
        cv_puts(tx + 1, 0, title, attr);
        cv_put(tx + tl_ - 1, 0, ' ', attr);
    }
}

void cv_present(void) {
    if (!open_) return;
    if (!gfx_mode) {
        vid_present();
        return;
    }
    for (int y = 0; y < ch; y++)
        if (dirty_rows & (1ull << y)) draw_row_px(y);
    dirty_rows = 0;
}

void cv_close(void) {
    if (!open_) return;
    if (gfx_mode) {
        const size_t rb = row_bytes();
        for (int py = 0; py < ch * VID_FONT_H; py++) {
            if (gfx_psram) vid_gfx_pace();
            memcpy(row_ptr(oy * VID_FONT_H + py), (uint8_t *)saved + (size_t)py * rb, rb);
        }
    } else {
        const int sw = cw + 2, sh = ch + 1, cols = vid_cols(), rows = vid_rows();
        for (int j = 0; j < sh; j++)
            for (int i = 0; i < sw; i++) {
                const int xx = ox + i, yy = oy + j;
                if (xx < cols && yy < rows) vid_cells()[yy * cols + xx] = ((uint32_t *)saved)[j * sw + i];
            }
    }
    if (borrowing) {
        for (int c = 0; c < 16; c++) vid_gfx_palette(borrowed[c], borrowed_rgb[c]);
        borrowing = false;
    }
    free(saved);
    saved = NULL;
    open_ = false;
}
