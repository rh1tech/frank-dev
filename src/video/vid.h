/*
 * frank-dev — the screen: HDMI through frank-sdk's psx_video (HSTX), 640x480@60
 * or 800x600@72, drawn line by line on core 1 from a text cell buffer; or,
 * built with -pio (FRANKDEV_VIDEO_PIO), through its hdmi_pio: 640x480 only,
 * 16 colours at 640 across, 256 at 320 (vid.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Text mode: a cell is 32 bits, a glyph index in bits 0-15 (vid_glyph() turns
 * a Unicode code point into one) and the attribute in bits 16-23: foreground
 * in its low nibble, background in its high nibble (16 background colours),
 * the PC's layout. The 16 colours come from a palette the program may change.
 * The 8x16 cell gives 80x30 at 640x480 and 100x37 at 800x600 (4 black lines
 * above and below).
 *
 * The font is Terminus 8x16 (ter-u16n): a bitmap font drawn for this cell, so
 * every stroke is one whole pixel wide; diagonal steps get a faint shade
 * (light anti-aliasing, 16 levels between a cell's two colours). The letters
 * Terminus lacks (some Vietnamese) come from Fira Mono. tools/mkcellfont.py
 * makes src/video/font.h. It covers the Latin, Greek and Cyrillic scripts and
 * the usual symbols; a code point it lacks shows as U+FFFD.
 *
 * The line interrupt (core 1, frank-sdk psx_video) turns a cell row's scan
 * line into BGR555 pixels in one of four SRAM line buffers; the HSTX DMA
 * sends it a line or two later. Nothing here may be called from core 1 but
 * the renderer itself.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define VID_MAX_COLS 100
#define VID_MAX_ROWS 37
#define VID_FONT_H 16

#define VID_CELL(glyph, attr) ((uint32_t)(glyph) | (uint32_t)(attr) << 16)
#define VID_CELL_ATTR(c) ((uint8_t)((c) >> 16))
#define VID_CELL_GLYPH(c) ((uint16_t)(c))

typedef enum {
    VID_640x480 = 0,
    VID_800x600 = 1,
} vid_res_t;

/* After frank_init() and before core 1 starts. */
void vid_init(vid_res_t res);
/* Core 1's entry: starts the output and stays in its interrupts. */
void vid_core1_main(void);
/* Switch the resolution at any time (the screen goes black for a frame; the
 * cells are cleared, as the grid changes). */
void vid_set_res(vid_res_t res);
vid_res_t vid_res(void);

int vid_cols(void);
int vid_rows(void);
/* The cell buffer, vid_cols() wide: written by core 0 at any time. */
uint32_t *vid_cells(void);
/* what was drawn since the last time onto the screen (sys_poll() does it) */
void vid_present(void);

/* The glyph for a code point (0, the replacement, when the font lacks it) */
uint16_t vid_glyph(uint32_t cp);
/* Glyphs of the firmware's own, after the font's (a picture in cells: the
 * logo): 16 rows of 8 pixels, 4-bit coverage, the left pixel lowest, as the
 * font's. A cell shows one with VID_CELL(vid_user_glyph(i), attr). */
#define VID_USER_GLYPHS 160
uint16_t vid_user_glyph(int i);
void vid_set_user_glyph(int i, const uint32_t rows[16]);
/* A glyph's code point (screen dumps) */
uint32_t vid_glyph_cp(uint16_t glyph);
int vid_glyph_count(void);
bool vid_has_glyph(uint32_t cp);

/* The fonts: frank-linux's (the IBM VGA sheet and Terminus Bold, crisp) and
 * Terminus with its diagonals softened; the same glyphs, so the screen keeps
 * its cells when the font changes. */
enum { VID_FONT_VGA, VID_FONT_TERMINUS };
void vid_set_font(int font);
int vid_font(void);

/* 16 colours, 0xRRGGBB each; shown from the next line on. */
void vid_set_palette16(const uint32_t rgb[16]);
void vid_set_color(int i, uint32_t rgb);
uint32_t vid_color(int i);

/* The hardware cursor: an underline that blinks (rows 14-15 of the cell). */
void vid_cursor(int col, int row, bool visible);

/* The graphics modes: 320x240 at 4 bits a pixel (16 colours), 8 (a 256-colour
 * palette) or 16 (BGR555, no palette), each pixel 2x2 at 640x480; 640x480 at 1, 2, 4 or
 * 8 bits and 800x600 at 1, 2 or 4, through the palette's first 2, 4, 16 or
 * 256 colours.
 * Rows of pitch bytes; in a byte the leftmost pixel is in the high bits. The
 * buffer is in SRAM when it fits, else in PSRAM: then core 1 copies its rows
 * ahead of the beam into an SRAM cache, and a row not there in time shows
 * black for a frame (writers call vid_gfx_pace()). The text mode comes back. */
typedef struct {
    uint8_t *fb;            /* the buffer to draw on (the hidden one when doubled) */
    int w, h, bpp, pitch;
    bool psram, doubled;
} vid_gfx_t;
#define VID_GFX_W 320
#define VID_GFX_H 240
bool vid_gfx_open(int w, int h, int bpp);
void vid_gfx_close(void);           /* back to the text mode, cells as they were */
const vid_gfx_t *vid_gfx(void);     /* NULL in the text mode */
/* A crash: the text mode back at once, from any context (a fault handler on
 * core 0; core 1 goes on showing). The graphics buffer is left as it is.
 * False when core 1 is not showing anything yet (a crash early in the boot). */
bool vid_crash_text(void);
/* the buffer being shown (gfx.fb when not doubled); psram: it lives in PSRAM (pace the writes) */
uint8_t *vid_gfx_shown(bool *psram);
uint8_t *vid_gfx_double(void);      /* a second buffer to draw on; NULL: no memory */
uint8_t *vid_gfx_flip(void);        /* show the drawn one at the next frame; the one to draw on now */
void vid_gfx_palette(int i, uint32_t rgb);
uint32_t vid_gfx_palette_get(int i);
/* rows of a PSRAM buffer not ready when shown (black for a frame) */
uint32_t vid_gfx_misses(void);
/* before writing a row of a PSRAM buffer: lets the scan-out keep up (at most 400 us) */
void vid_gfx_pace(void);
/* The PicoMite's layouts for the open mode (its loadable programs, app/):
 * lsb_first, the leftmost pixel in a byte's low bits (1, 2, 4 bits); rgb555,
 * 16 bits as RGB555 with red in the high bits. Both go with the mode. */
void vid_gfx_layout(bool lsb_first, bool rgb555);
/* the old names: 320x240x8 */
uint8_t *vid_gfx_begin(void);
void vid_gfx_end(void);
uint8_t *vid_gfx_fb(void);
/* a character's 16 rows: 8 pixels each, 4 bits of coverage a pixel, the left one lowest */
const uint32_t *vid_font_rows(uint32_t cp);

/* Frames shown since the start; waits for the next one. */
uint32_t vid_frame(void);
void vid_wait_frame(void);
