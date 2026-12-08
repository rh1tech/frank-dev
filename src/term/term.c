/*
 * frank-dev — the text terminal (see term.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "term.h"

#include <stdio.h>
#include <string.h>

#include "util/text.h"
#include "video/vid.h"

/* ---- the screen ---- */

void scr_put(int x, int y, uint32_t cp, uint8_t a) {
    if (x < 0 || y < 0 || x >= vid_cols() || y >= vid_rows()) return;
    vid_cells()[y * vid_cols() + x] = VID_CELL(vid_glyph(cp), a);
}

int scr_putsn(int x, int y, const char *s, int w, uint8_t a, bool pad) {
    int n = 0;
    uint32_t cp;
    while (n < w && (cp = utf8_next(&s)) != 0) scr_put(x + n++, y, cp, a);
    const int used = n;
    if (pad)
        while (n < w) scr_put(x + n++, y, ' ', a);
    return used;
}

int scr_puts(int x, int y, const char *s, uint8_t a) { return scr_putsn(x, y, s, 1 << 20, a, false); }

void scr_fill(int x, int y, int w, int h, uint32_t cp, uint8_t a) {
    const uint32_t cell = VID_CELL(vid_glyph(cp), a);
    const int cols = vid_cols(), rows = vid_rows();
    for (int j = y < 0 ? 0 : y; j < y + h && j < rows; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < cols; i++) vid_cells()[j * cols + i] = cell;
}

void scr_attr(int x, int y, int w, uint8_t a) {
    if (y < 0 || y >= vid_rows()) return;
    for (int i = x < 0 ? 0 : x; i < x + w && i < vid_cols(); i++) {
        uint32_t *c = &vid_cells()[y * vid_cols() + i];
        *c = VID_CELL(VID_CELL_GLYPH(*c), a);
    }
}

uint32_t scr_get_cp(int x, int y) {
    if (x < 0 || y < 0 || x >= vid_cols() || y >= vid_rows()) return ' ';
    return vid_glyph_cp(VID_CELL_GLYPH(vid_cells()[y * vid_cols() + x]));
}

/* ---- the terminal ---- */

static int wx, wy, ww = 80, wh = 30, cx, cy;
static uint8_t attr = 0x07;
static bool cur_vis = true;
static bool win_set;

static void sync_cursor(void) { vid_cursor(wx + cx, wy + cy, cur_vis); }

void term_window(int x, int y, int w, int h) {
    wx = x, wy = y, ww = w, wh = h, cx = cy = 0;
    win_set = true;
    sync_cursor();
}

static void ensure_win(void) {
    if (!win_set) term_window(0, 0, vid_cols(), vid_rows());
}

void term_attr(uint8_t a) { attr = a; }
uint8_t term_get_attr(void) { return attr; }
void term_goto(int x, int y) {
    ensure_win();
    cx = x < 0 ? 0 : x >= ww ? ww - 1 : x;
    cy = y < 0 ? 0 : y >= wh ? wh - 1 : y;
    sync_cursor();
}
void term_where(int *x, int *y) { *x = cx, *y = cy; }
void term_size(int *w, int *h) {
    ensure_win();
    *w = ww, *h = wh;
}
/* from the cursor: 0 to the line's end, 1 its start, 2 the whole line */
void term_erase_line(int how) {
    ensure_win();
    const int x0 = how == 0 ? cx : 0, x1 = how == 1 ? cx + 1 : ww;
    if (x1 > x0) scr_fill(wx + x0, wy + cy, x1 - x0, 1, ' ', attr);
}
void term_show_cursor(bool on) {
    cur_vis = on;
    sync_cursor();
}

void term_clear(void) {
    ensure_win();
    scr_fill(wx, wy, ww, wh, ' ', attr);
    cx = cy = 0;
    sync_cursor();
}

static void scroll_up(void) {
    uint32_t *c = vid_cells();
    const int cols = vid_cols();
    for (int y = 0; y < wh - 1; y++)
        memmove(&c[(wy + y) * cols + wx], &c[(wy + y + 1) * cols + wx], (size_t)ww * sizeof *c);
    scr_fill(wx, wy + wh - 1, ww, 1, ' ', attr);
}

static void newline(void) {
    cx = 0;
    if (++cy >= wh) {
        cy = wh - 1;
        scroll_up();
    }
}

void term_putc(uint32_t cp) {
    ensure_win();
    switch (cp) {
        case '\n': newline(); break;
        case '\r': cx = 0; break;
        case '\b': if (cx > 0) cx--; break;
        case '\t': do term_putc(' '); while (cx % 8); return;
        default:
            if (cp < 0x20) break;
            scr_put(wx + cx, wy + cy, cp, attr);
            if (++cx >= ww) newline();
    }
    sync_cursor();
}

void term_puts(const char *s) {
    uint32_t cp;
    while ((cp = utf8_next(&s)) != 0) term_putc(cp);
}

void term_vprintf(const char *fmt, va_list ap) {
    char buf[512];
    vsnprintf(buf, sizeof buf, fmt, ap);
    term_puts(buf);
}

void term_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    term_vprintf(fmt, ap);
    va_end(ap);
}
