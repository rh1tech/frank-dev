/*
 * frank-dev — the screen (see vid.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * frank_video_init() sets psx_video up with frank-sdk's HDMI audio ring (so
 * frank_audio's HDMI output keeps working), then this file takes the line and
 * vsync callbacks and the mode over. The text renderer follows Protea's
 * render_ctext256 (protea/firmware/rp2350/src/textmode_render.c): one font row
 * per cell, expanded into the line buffer. The font is anti-aliased (a 4-bit
 * coverage per pixel): the 16 shades between a cell's two colours come from a
 * table built on core 0 for all 256 attributes whenever the palette changes,
 * so the interrupt only looks pixels up. The font (76 KB) is in SRAM: the
 * interrupt must never wait for flash.
 *
 * With FRANKDEV_VIDEO_PIO (build.sh -pio) the picture goes out through
 * frank-sdk's PIO HDMI (hdmi_pio) instead: palette indices a row, 640x480 in
 * 16 colours for the text and the 1, 2 and 4-bit modes, 320x240 in 256 for
 * the 8 and 4-bit ones; no 800x600, no 16-bit lines, and the font's shading
 * becomes a plain edge (the hardware has no colours between two of the 16).
 * With FRANKDEV_VIDEO_VGA (build.sh -vga), the same rows through its vga_pio:
 * the 2-bit ladder's 64 colours, every mode but 800x600 (the 8-bit ones in
 * the palette's nearest, the 16-bit ones in a fixed 64-colour palette).
 */
#include "vid.h"

#include <stdlib.h>
#include <string.h>

#include "frank/platform.h"
#include "frank/video.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
/* the indexed back-ends (a row of palette indices to frank-sdk's driver): PIO HDMI or VGA */
#if FRANKDEV_VIDEO_PIO || FRANKDEV_VIDEO_VGA
#define VID_IDX 1
#else
#define VID_IDX 0
#endif
#if FRANKDEV_VIDEO_PIO
#include "hdmi_pio.h"
static inline bool vid_pal_pending(void) { return hdmi_pio_palette_pending(); }
#elif FRANKDEV_VIDEO_VGA
#include "vga_pio.h"
static inline bool vid_pal_pending(void) { return vga_pio_palette_pending(); }
#else
#include "psx_video.h"
#endif

#include "font.h"
#include "font_vga.h"

/* the font in use, in SRAM (the interrupt must never wait for flash): a copy
 * of one of the two in flash, which have the same glyphs in the same order */
/* the font in use, then VID_USER_GLYPHS glyphs of the firmware's own (the logo) */
static uint32_t font_bits[(FONT_GLYPHS + VID_USER_GLYPHS) * 16] __attribute__((aligned(4)));
static int font_now = -1;

/* ---- state shared with the renderer (SRAM) ---- */
/* Two screens: everything draws on cells (vid_cells()), and vid_present()
 * copies them to shown, which the interrupt reads, when the drawing is done.
 * A screen redrawn in place (cleared, then filled) is never seen half done:
 * that was the flicker of a scrolling panel and a moving editor cursor. */
static uint32_t cells[VID_MAX_COLS * VID_MAX_ROWS] __attribute__((aligned(4)));
static uint32_t shown[VID_MAX_COLS * VID_MAX_ROWS] __attribute__((aligned(4)));
static volatile bool dirty;
static uint32_t pal_rgb[16];
/* blend[attr][k]: background + (foreground - background) * k / 15, BGR555 */
static uint16_t blend[256][16] __attribute__((aligned(4)));
static volatile int cols = 80, rows = 30, top = 0;
static volatile int cur_col, cur_row;          /* the shown cursor */
static volatile bool cur_on;
static int want_col, want_row;                   /* the drawn one, shown with the cells */
static bool want_on;
static volatile uint32_t frames;
static vid_res_t cur_res;

#if !VID_IDX
/* the HSTX DMA reads a line one to two lines after its callback: four buffers */
static uint16_t lines[4][800] __attribute__((aligned(4)));
static uint16_t black[800] __attribute__((aligned(4)));
#endif

#if VID_IDX
static volatile bool pio_pal_dirty;
#endif
static void build_blend(void) {
    for (int a = 0; a < 256; a++) {
        const uint32_t f = pal_rgb[a & 15], b = pal_rgb[a >> 4];
        for (int k = 0; k < 16; k++) {
            uint32_t ch[3];
            for (int c = 0; c < 3; c++) {
                const int fv = (int)(f >> (16 - 8 * c)) & 255, bv = (int)(b >> (16 - 8 * c)) & 255;
                ch[c] = (uint32_t)(bv + ((fv - bv) * k + 7) / 15) >> 3;   /* R, G, B, 5 bits */
            }
            blend[a][k] = (uint16_t)(ch[0] | ch[1] << 5 | ch[2] << 10);
        }
    }
#if VID_IDX
    pio_pal_dirty = true;   /* (the text's 16 colours in the PIO's tables: pio_palette_apply) */
#endif
}

/* ---- the graphics modes (see vid.h): a frame buffer of 1, 2, 4, 8 or 16 bits
 * a pixel, rows of `pitch` bytes, the leftmost pixel in a byte's high bits ---- */
static uint8_t *volatile gfx_fb;         /* the shown buffer; NULL: the text mode */
static uint8_t *volatile gfx_next;       /* shown from the next frame on (a flip) */
static vid_gfx_t gfx;                    /* the mode; gfx.fb the buffer drawn on */
static uint8_t *gfx_bufs[2];
static bool gfx_psram[2];
static uint16_t gpal[256];               /* BGR555 */
/* A buffer in PSRAM is never read by the line interrupt: PSRAM reads wait
 * behind core 0's, the interrupt comes late and the HDMI output loses step
 * (frank-sdk gotchas psram-loops-starve-scanout, dma-and-psram-during-video).
 * Core 1's loop copies the rows ahead of the beam into this SRAM cache; the
 * interrupt takes them from here, and shows a row it does not find black. */
#define RC_N 32
static uint8_t *volatile rowcache;       /* RC_N rows of pitch bytes, or NULL: read the buffer */
static volatile uint32_t rc_tag[RC_N];   /* frame << 12 | row */
static volatile int beam_row = -1;       /* the last row the interrupt showed; -1 before the first */
static volatile int fill_row = -1;       /* the last row the cache holds for this frame */
static volatile uint32_t rc_miss;
/* bytes to pixels for the packed modes, rebuilt when the palette changes */
static uint16_t exp1[256][8] __attribute__((aligned(4)));
static uint16_t exp2[256][4] __attribute__((aligned(4)));
static uint32_t exp4[256];
/* the PicoMite's layouts (vid_gfx_layout): the leftmost pixel in a byte's low
 * bits; 16 bits as RGB555, red in the high bits */
static bool lsb_first, rgb555;

static void build_expand(int from, int to) {
    if (gfx.bpp == 1 && from <= 1)
        for (int b = 0; b < 256; b++)
            for (int k = 0; k < 8; k++) exp1[b][k] = gpal[(b >> (lsb_first ? k : 7 - k)) & 1];
    if (gfx.bpp == 2 && from <= 3)
        for (int b = 0; b < 256; b++)
            for (int k = 0; k < 4; k++) exp2[b][k] = gpal[(b >> (lsb_first ? 2 * k : 6 - 2 * k)) & 3];
    if (gfx.bpp == 4 && from <= 15)
        for (int b = 0; b < 256; b++)
            exp4[b] = lsb_first ? gpal[b & 15] | (uint32_t)gpal[b >> 4] << 16
                                : gpal[b >> 4] | (uint32_t)gpal[b & 15] << 16;
    (void)to;
}

#if VID_IDX
/* ---- the PIO back-end: a row of palette indices for hdmi_pio ---- */
static uint8_t pio_line[640] __attribute__((aligned(4)));
/* a 16-bit pixel's three fields (high, middle, low 5 bits) to their RGB222
 * index bits, for each order: in SRAM, never const (flash reads in the line
 * interrupt wait behind a program's PSRAM traffic: a line late, rows torn) */
static uint8_t idx555_rgb[96], idx555_bgr[96];
static void make_idx555(void) {
    for (int v = 0; v < 32; v++) {
        const uint8_t l = (uint8_t)((v * 3 + 15) / 31);      /* 0..3 */
        idx555_rgb[v] = (uint8_t)(l << 4), idx555_rgb[32 + v] = (uint8_t)(l << 2), idx555_rgb[64 + v] = l;   /* R high */
        idx555_bgr[v] = l, idx555_bgr[32 + v] = (uint8_t)(l << 2), idx555_bgr[64 + v] = (uint8_t)(l << 4);   /* B high */
    }
}
static volatile bool pio_blank;          /* a mode change under way: black rows */
static uint32_t gpal_rgb[256];           /* the graphics palette, 0xRRGGBB, for the PIO's tables */
static volatile bool pio_gfx_pal;        /* the tables hold the graphics palette (else the text's 16) */

/* a row of the buffer in SRAM: the buffer's own, or its row-cache copy; NULL
 * if the cache does not have it in time */
static const uint8_t *__not_in_flash_func(gfx_src_row)(uint32_t row) {
    beam_row = (int)row;
    if (rowcache) {
        const uint32_t slot = row % RC_N;
        if (rc_tag[slot] != ((frames & 0xFFFFFu) << 12 | row)) {
            rc_miss++;
            return NULL;
        }
        return (const uint8_t *)rowcache + slot * (uint32_t)gfx.pitch;
    }
    return gfx_fb + row * (uint32_t)gfx.pitch;
}

static const uint8_t *__not_in_flash_func(pio_row)(uint32_t y) {
    if (pio_blank) return NULL;
    if (gfx_fb) {
        if (y >= (uint32_t)gfx.h) return NULL;
        const uint8_t *src = gfx_src_row(y);
        if (!src || gfx.bpp == 8) return src;          /* 8 bits: as it is */
        uint8_t *d = pio_line;
        const int n = gfx.pitch;
        if (gfx.bpp == 16) {                            /* the fixed palette: RGB222, a table in SRAM */
            const uint16_t *p = (const uint16_t *)src;
            const uint8_t *t = rgb555 ? idx555_rgb : idx555_bgr;
            for (int i = 0; i < gfx.w; i++) {
                const unsigned c = p[i];
                d[i] = (uint8_t)(t[c >> 10 & 31] | t[32 + (c >> 5 & 31)] | t[64 + (c & 31)]);
            }
            return pio_line;
        }
        if (gfx.bpp == 4)
            for (int i = 0; i < n; i++, d += 2) {
                const uint8_t b = src[i];
                d[0] = lsb_first ? b & 15 : b >> 4, d[1] = lsb_first ? b >> 4 : b & 15;
            }
        else if (gfx.bpp == 2)
            for (int i = 0; i < n; i++, d += 4)
                for (int k = 0; k < 4; k++) d[k] = (src[i] >> (lsb_first ? 2 * k : 6 - 2 * k)) & 3;
        else
            for (int i = 0; i < n; i++, d += 8)
                for (int k = 0; k < 8; k++) d[k] = (src[i] >> (lsb_first ? k : 7 - k)) & 1;
        return pio_line;
    }
    /* the text: each pixel its cell's foreground where the glyph covers it more than half, else its background */
    const int ty = (int)y - top;
    if (ty < 0 || ty >= rows * VID_FONT_H) return NULL;
    const int row = ty >> 4, sub = ty & 15;
    const uint32_t *c = &shown[row * cols];
    const uint32_t *bits = &font_bits[sub];
    const int ccol = (cur_on && cur_row == row && sub >= 14 && (frames & 16)) ? cur_col : -1;
    uint8_t *d = pio_line;
    for (int x = 0; x < cols; x++, d += 8) {
        const uint32_t v = c[x];
        const uint8_t a = (uint8_t)(v >> 16), fg = a & 15, bg = a >> 4;
        uint32_t g = bits[(v & 0xFFFF) * 16];
        if (x == ccol) g = 0xFFFFFFFFu;
        for (int k = 0; k < 8; k++, g >>= 4) d[k] = (g & 8) ? fg : bg;
    }
    return pio_line;
}

/* the palette into the PIO's tables: the graphics mode's 256, or the text's
 * 16; without waiting (from an interrupt too) it is left for the next call
 * while the last one is not shown yet */
static void pio_palette_apply(bool wait) {
    if (!wait && vid_pal_pending()) return;
    static uint8_t rgb[256 * 3];
    for (int i = 0; i < 256; i++) {
        const uint32_t c = pio_gfx_pal ? gpal_rgb[i] : i < 16 ? pal_rgb[i] : 0;
        rgb[i * 3] = (uint8_t)(c >> 16), rgb[i * 3 + 1] = (uint8_t)(c >> 8), rgb[i * 3 + 2] = (uint8_t)c;
    }
    pio_pal_dirty = false;
    frank_video_set_palette(rgb, 3);
}

/* the output's mode for a screen of w pixels across, black meanwhile, its palette loaded */
static void pio_mode(int w, bool gfx_pal) {
    pio_blank = true;
    __dmb();
    frank_video_set_mode(w == 320 ? 320 : 640, w == 320 ? 240 : 480);   /* (from the next vblank) */
    pio_gfx_pal = gfx_pal;
    pio_palette_apply(true);
    while (vid_pal_pending()) tight_loop_contents();
    __dmb();
    pio_blank = false;
}
#else
static void __not_in_flash_func(on_line_gfx)(uint32_t y, psxv_line_t *line) {
    const uint8_t *fb = gfx_fb;
    const int w = gfx.w, h = gfx.h, pitch = gfx.pitch, bpp = gfx.bpp;
    const bool dbl = w == 320;
    const uint32_t row = dbl ? y >> 1 : y;
    uint16_t *dst = lines[row & 3];
    line->mode = dbl ? PSXV_LINE_DOUBLE : PSXV_LINE_NATIVE;
    line->pixels = dst;
    if (row >= (uint32_t)h) {
        line->pixels = black;
        return;
    }
    if (dbl && (y & 1)) return;           /* the row again: the buffer is ready */
    beam_row = (int)row;
    const uint8_t *src;
    if (rowcache) {
        const uint32_t slot = row % RC_N;
        if (rc_tag[slot] != ((frames & 0xFFFFFu) << 12 | row)) {
            rc_miss++;
            line->pixels = black;
            return;
        }
        src = (const uint8_t *)rowcache + slot * (uint32_t)pitch;
    } else {
        src = fb + row * (uint32_t)pitch;
    }
    if (bpp == 8) {
        const uint32_t *s = (const uint32_t *)src;
        uint32_t *d = (uint32_t *)dst;
        for (int i = 0; i < w / 4; i++) {
            const uint32_t p = s[i];
            d[2 * i] = gpal[p & 0xFF] | (uint32_t)gpal[(p >> 8) & 0xFF] << 16;
            d[2 * i + 1] = gpal[(p >> 16) & 0xFF] | (uint32_t)gpal[p >> 24] << 16;
        }
    } else if (bpp == 16) {
        const uint32_t *s = (const uint32_t *)src;
        uint32_t *d = (uint32_t *)dst;
        if (rgb555)                       /* red and blue change places, two pixels at a time */
            for (int i = 0; i < w / 2; i++) {
                const uint32_t p = s[i];
                d[i] = (p & 0x03E003E0u) | (p >> 10 & 0x001F001Fu) | (p & 0x001F001Fu) << 10;
            }
        else
            for (int i = 0; i < w / 2; i++) d[i] = s[i];
    } else if (bpp == 4) {
        uint32_t *d = (uint32_t *)dst;
        for (int i = 0; i < w / 2; i++) d[i] = exp4[src[i]];
    } else if (bpp == 2) {
        uint32_t *d = (uint32_t *)dst;
        for (int i = 0; i < w / 4; i++) {
            const uint32_t *e = (const uint32_t *)exp2[src[i]];
            d[0] = e[0], d[1] = e[1], d += 2;
        }
    } else {
        uint32_t *d = (uint32_t *)dst;
        for (int i = 0; i < w / 8; i++) {
            const uint32_t *e = (const uint32_t *)exp1[src[i]];
            d[0] = e[0], d[1] = e[1], d[2] = e[2], d[3] = e[3], d += 4;
        }
    }
}

static void __not_in_flash_func(on_line)(uint32_t y, psxv_line_t *line) {
    if (gfx_fb) {
        on_line_gfx(y, line);
        return;
    }
    line->mode = PSXV_LINE_NATIVE;
    const int ty = (int)y - top;
    if (ty < 0 || ty >= rows * VID_FONT_H) {
        line->pixels = black;
        return;
    }
    const int row = ty >> 4, sub = ty & 15;
    const uint32_t *c = &shown[row * cols];
    const uint32_t *bits = &font_bits[sub];
    uint32_t *d = (uint32_t *)lines[y & 3];
    const int n = cols;
    const int ccol = (cur_on && cur_row == row && sub >= 14 && (frames & 16)) ? cur_col : -1;
    for (int x = 0; x < n; x++) {
        const uint32_t v = c[x];
        const uint16_t *b = blend[(v >> 16) & 255];
        uint32_t g = bits[(v & 0xFFFF) * 16];
        if (x == ccol) g = 0xFFFFFFFFu;
        /* two pixels a word, the left one in the low half */
        d[0] = b[g & 15] | (uint32_t)b[(g >> 4) & 15] << 16;
        d[1] = b[(g >> 8) & 15] | (uint32_t)b[(g >> 12) & 15] << 16;
        d[2] = b[(g >> 16) & 15] | (uint32_t)b[(g >> 20) & 15] << 16;
        d[3] = b[(g >> 24) & 15] | (uint32_t)b[g >> 28] << 16;
        d += 4;
    }
    line->pixels = lines[y & 3];
}

#endif

static void __not_in_flash_func(on_vsync)(void) {
    if (gfx_next) gfx_fb = gfx_next, gfx_next = NULL;     /* a flip, between frames */
    frames++;
    beam_row = -1;
    fill_row = -1;
}

/* core 1, between interrupts: the next rows of a PSRAM buffer into the cache */
static void __not_in_flash_func(prefetch)(void) {
    const uint8_t *fb = gfx_fb;
    uint8_t *const rc = rowcache;          /* close clears it, then waits a frame to free it */
    const int h = gfx.h, pitch = gfx.pitch;
    if (!fb || !rc) return;
    const uint32_t f = frames & 0xFFFFFu;
    const int b = beam_row;
    int last = b + RC_N - 1;               /* the slot after that is the row on show */
    if (last >= h) last = h - 1;
    for (int r = b + 1; r <= last; r++) {
        const uint32_t slot = (uint32_t)r % RC_N, tag = f << 12 | (uint32_t)r;
        if (rc_tag[slot] == tag) continue;
        if ((frames & 0xFFFFFu) != f || gfx_fb != fb) return;   /* a new frame came: start again */
        memcpy(rc + slot * (uint32_t)pitch, fb + (uint32_t)r * (uint32_t)pitch, (size_t)pitch);
        __dmb();
        rc_tag[slot] = tag;
        fill_row = r;
    }
}

/* core 0, about to write a PSRAM buffer: wait while the cache's lead over the
 * beam is short, so core 1's row copies are not starved (frank-castle's
 * Video_PsramPace); never more than 400 us */
void vid_gfx_pace(void) {
    if (!rowcache) return;
    const uint32_t t0 = time_us_32();
    for (;;) {
        const int b = beam_row, f = fill_row;
        if (b < 0 || f >= gfx.h - 1 || f - b >= RC_N - 8) return;
        if (time_us_32() - t0 > 400) return;
        tight_loop_contents();
    }
}

/* ---- core 0 side ---- */

static const uint32_t default_pal[16] = {
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
};

uint16_t vid_glyph(uint32_t cp) {
    int lo = 0, hi = FONT_RANGES - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (cp < font_map[mid].first) hi = mid - 1;
        else if (cp > font_map[mid].last) lo = mid + 1;
        else return (uint16_t)(font_map[mid].glyph + (cp - font_map[mid].first));
    }
    return 0;
}

uint32_t vid_glyph_cp(uint16_t g) { return g < FONT_GLYPHS ? font_cp[g] : 0xFFFD; }
int vid_glyph_count(void) { return FONT_GLYPHS; }

uint16_t vid_user_glyph(int i) { return (uint16_t)(FONT_GLYPHS + (i < 0 ? 0 : i >= VID_USER_GLYPHS ? VID_USER_GLYPHS - 1 : i)); }
void vid_set_user_glyph(int i, const uint32_t rows[16]) {
    if (i < 0 || i >= VID_USER_GLYPHS) return;
    for (int r = 0; r < 16; r++) font_bits[(FONT_GLYPHS + i) * 16 + r] = rows[r];
}
bool vid_has_glyph(uint32_t cp) { return cp == 0xFFFD || vid_glyph(cp) != 0; }

static void apply_res(vid_res_t res) {
#if VID_IDX
    res = VID_640x480;                  /* (PIO HDMI: 640x480 only) */
#endif
    cur_res = res;
    const int w = res == VID_800x600 ? 800 : 640, h = res == VID_800x600 ? 600 : 480;
    const int nc = w / 8, nr = h / VID_FONT_H;
    const uint32_t blank = VID_CELL(vid_glyph(' '), 0x07);
    /* blank while the grid changes, then the new geometry */
    rows = 0;
    __dmb();
    cols = nc;
    top = (h - nr * VID_FONT_H) / 2;
    for (int i = 0; i < VID_MAX_COLS * VID_MAX_ROWS; i++) cells[i] = shown[i] = blank;
    __dmb();
    rows = nr;
#if !VID_IDX
    psxv_set_mode(w, h);
#endif
}

void vid_set_font(int f) {
    if (f == font_now) return;
    font_now = f == VID_FONT_TERMINUS ? VID_FONT_TERMINUS : VID_FONT_VGA;
    /* word by word: the interrupt reads it meanwhile, and a glyph is at worst
     * half one font, half the other, for one frame */
    const uint32_t *src = font_now == VID_FONT_TERMINUS ? font_terminus_bits : font_vga_bits;
    for (int i = 0; i < FONT_GLYPHS * 16; i++) font_bits[i] = src[i];
}

int vid_font(void) { return font_now; }

void vid_init(vid_res_t res) {
    if (font_now < 0) vid_set_font(VID_FONT_VGA);
    vid_set_palette16(default_pal);
#if VID_IDX
    make_idx555();
    frank_video_set_mode(640, 480);     /* (before the init: hdmi_pio builds its tables for it) */
    frank_video_init();                 /* hdmi_pio, the HDMI audio ring, "~C video~" */
    frank_video_set_row_callback(pio_row);
    frank_video_set_vsync_callback(on_vsync);
    apply_res(res);
    pio_palette_apply(true);
#else
    frank_video_init();                 /* psx_video, the HDMI audio ring, "~C video~" */
    psxv_set_line_callback(on_line);
    psxv_set_vsync_callback(on_vsync);
    apply_res(res);
#endif
}

static volatile bool video_on;

bool vid_crash_text(void) {
    if (!video_on) return false;
    gfx_next = NULL;
    gfx_fb = NULL;                      /* the line IRQ shows the cells from the next line on */
    __dmb();
    want_on = false;
#if VID_IDX
    pio_mode(640, false);               /* (core 1's interrupt goes on: the vblank it waits for comes) */
#endif
    return true;
}

/* in RAM, as everything core 1 runs: the flash goes away while a UF2 is
 * written into it (frank/launch.h), and the picture must not */
void __not_in_flash_func(vid_core1_main)(void) {
    frank_video_start();                /* the line IRQ on this core */
    video_on = true;
    for (;;) {
        if (rowcache) prefetch();
        else __wfi();
    }
}

void vid_set_res(vid_res_t res) {
    if (res != cur_res) apply_res(res);
}
vid_res_t vid_res(void) { return cur_res; }
int vid_cols(void) { return cols; }
int vid_rows(void) { return rows; }
/* whoever asks for the cells writes them, as a rule */
uint32_t *vid_cells(void) {
    dirty = true;
    return cells;
}

void vid_present(void) {
#if VID_IDX
    if (pio_pal_dirty) pio_palette_apply(false);
#endif
    if (!dirty) return;
    dirty = false;
    memcpy(shown, cells, (size_t)(cols * rows) * sizeof cells[0]);
    cur_col = want_col, cur_row = want_row, cur_on = want_on;
}

void vid_set_color(int i, uint32_t rgb) {
    pal_rgb[i & 15] = rgb & 0xFFFFFF;
    build_blend();
}
void vid_set_palette16(const uint32_t rgb[16]) {
    for (int i = 0; i < 16; i++) pal_rgb[i] = rgb[i] & 0xFFFFFF;
    build_blend();
}
uint32_t vid_color(int i) { return pal_rgb[i & 15]; }

void vid_cursor(int col, int row, bool visible) {
    want_col = col, want_row = row, want_on = visible;
    dirty = true;
}

static vid_res_t res_before_gfx;

/* the row cache, for a buffer in PSRAM */
static bool rowcache_on(void) {
    if (rowcache) return true;
    uint8_t *c = frank_sram_malloc((size_t)RC_N * gfx.pitch);
    if (!c) return false;
    for (int i = 0; i < RC_N; i++) rc_tag[i] = 0xFFFFFFFFu;
    __dmb();
    rowcache = c;
    return true;
}

/* SRAM when it fits with room to spare (the line interrupt reads it); else PSRAM */
static uint8_t *gfx_alloc(size_t n, bool *psram) {
    uint8_t *b = NULL;
    *psram = false;
    if (n + 24 * 1024 <= frank_sram_free()) b = frank_sram_malloc(n);
    if (!b) b = frank_psram_malloc(n), *psram = b != NULL;
    if (b) memset(b, 0, n);
    return b;
}

static bool mode_ok(int w, int h, int bpp) {
#if FRANKDEV_VIDEO_PIO
    /* PIO HDMI: 320x240 in 256 colours, 640x480 in the first 16; no 16-bit lines, no 800x600 */
    if (w == 320 && h == 240) return bpp == 4 || bpp == 8;
    if (w == 640 && h == 480) return bpp == 1 || bpp == 2 || bpp == 4;
    return false;
#elif FRANKDEV_VIDEO_VGA
    /* VGA: all but 800x600 (the pixel clock does not divide 504 MHz) */
    if (w == 320 && h == 240) return bpp == 4 || bpp == 8 || bpp == 16;
    if (w == 640 && h == 480) return bpp == 1 || bpp == 2 || bpp == 4 || bpp == 8;
    return false;
#endif
    if (w == 320 && h == 240) return bpp == 4 || bpp == 8 || bpp == 16;
    if (w == 640 && h == 480) return bpp == 1 || bpp == 2 || bpp == 4 || bpp == 8;
    /* not 8 bits: 480 KB in PSRAM, read at 35 MB/s, is more than the bus gives the scan-out */
    if (w == 800 && h == 600) return bpp == 1 || bpp == 2 || bpp == 4;
    return false;
}

bool vid_gfx_open(int w, int h, int bpp) {
    if (!mode_ok(w, h, bpp)) return false;
    vid_gfx_close();
    const int pitch = w * bpp / 8;
    bool ps;
    uint8_t *fb = gfx_alloc((size_t)pitch * h, &ps);
    if (!fb) return false;
    gfx = (vid_gfx_t){fb, w, h, bpp, pitch, ps, false};
    gfx_bufs[0] = fb, gfx_psram[0] = ps;
    gfx_bufs[1] = NULL;
    if (ps && !rowcache_on()) {
        free(fb);
        memset(&gfx, 0, sizeof gfx);
        gfx_bufs[0] = NULL;
        return false;
    }
    for (int i = 0; i < 256; i++)       /* a start: the text colours, then a grey ramp */
        gpal[i] = 0;
    for (int i = 0; i < 256; i++) vid_gfx_palette(i, i < 16 ? pal_rgb[i] : (uint32_t)((i * 0x010101) & 0xFFFFFF));
    res_before_gfx = cur_res;
#if VID_IDX
    if (bpp == 16)                      /* the rows become RGB222 indices: that palette */
        for (int i = 0; i < 256; i++)
            gpal_rgb[i] = i < 64 ? (uint32_t)((i >> 4) * 85) << 16 | (uint32_t)(((i >> 2) & 3) * 85) << 8 | (uint32_t)((i & 3) * 85) : 0;
    pio_blank = true;
    __dmb();
    gfx_fb = fb;
    pio_mode(w, true);
#else
    const vid_res_t need = w == 800 ? VID_800x600 : VID_640x480;
    if (cur_res != need) {
        cur_res = need;
        psxv_set_mode(w == 800 ? 800 : 640, w == 800 ? 600 : 480);
    }
    __dmb();
    gfx_fb = fb;
#endif
    return true;
}

uint8_t *vid_gfx_begin(void) { return vid_gfx_open(VID_GFX_W, VID_GFX_H, 8) ? gfx.fb : NULL; }

void vid_gfx_close(void) {
    if (!gfx_fb) return;
#if VID_IDX
    pio_blank = true;                   /* (the text, until the mode is 640x480 again) */
    __dmb();
#endif
    gfx_fb = NULL;
    gfx_next = NULL;
    __dmb();
    vid_wait_frame();                   /* the interrupt is done with it */
    uint8_t *c = rowcache;
    rowcache = NULL;
    __dmb();
    vid_wait_frame();                   /* core 1 is out of prefetch() */
    if (c) free(c);
    for (int i = 0; i < 2; i++)
        if (gfx_bufs[i]) free(gfx_bufs[i]), gfx_bufs[i] = NULL;
    memset(&gfx, 0, sizeof gfx);
    lsb_first = rgb555 = false;
#if VID_IDX
    pio_mode(640, false);
#else
    if (res_before_gfx != cur_res) apply_res(res_before_gfx);
#endif
}

void vid_gfx_layout(bool lsb_first_, bool rgb555_) {
    lsb_first = lsb_first_, rgb555 = rgb555_;
    build_expand(0, 255);
}

void vid_gfx_end(void) { vid_gfx_close(); }

const vid_gfx_t *vid_gfx(void) { return gfx_fb ? &gfx : NULL; }
uint8_t *vid_gfx_shown(bool *psram) {
    uint8_t *s = gfx_fb;
    if (psram) *psram = s && (s == gfx_bufs[1] ? gfx_psram[1] : gfx_psram[0]);
    return s;
}
uint8_t *vid_gfx_fb(void) { return gfx_fb ? gfx.fb : NULL; }

uint8_t *vid_gfx_double(void) {
    if (!gfx_fb) return NULL;
    if (!gfx_bufs[1]) {
        bool ps;
        gfx_bufs[1] = gfx_alloc((size_t)gfx.pitch * gfx.h, &ps);
        if (!gfx_bufs[1]) return NULL;
        if (ps && !rowcache_on()) {
            free(gfx_bufs[1]);
            gfx_bufs[1] = NULL;
            return NULL;
        }
        gfx_psram[1] = ps;
        memcpy(gfx_bufs[1], gfx_bufs[0], (size_t)gfx.pitch * gfx.h);
    }
    gfx.doubled = true;
    gfx.fb = gfx_fb == gfx_bufs[0] ? gfx_bufs[1] : gfx_bufs[0];
    gfx.psram = gfx.fb == gfx_bufs[1] ? gfx_psram[1] : gfx_psram[0];
    return gfx.fb;
}

uint8_t *vid_gfx_flip(void) {
    if (!gfx_fb) return NULL;
    if (!gfx.doubled) {
        vid_wait_frame();
        return gfx.fb;
    }
    uint8_t *shown = gfx.fb;
    gfx_next = shown;
    while (gfx_next) tight_loop_contents();     /* swapped at the vsync */
    gfx.fb = shown == gfx_bufs[0] ? gfx_bufs[1] : gfx_bufs[0];
    gfx.psram = gfx.fb == gfx_bufs[1] ? gfx_psram[1] : gfx_psram[0];
    return gfx.fb;
}

void vid_gfx_palette(int i, uint32_t rgb) {
    i &= 255;
    gpal[i] = (uint16_t)(((rgb >> 19) & 31) | ((rgb >> 11) & 31) << 5 | ((rgb >> 3) & 31) << 10);
    if (i < 16) build_expand(i, i);
#if VID_IDX
    if (gfx_fb && gfx.bpp == 16) return;    /* (its rows are the fixed RGB222 palette's: not to be changed) */
    gpal_rgb[i] = rgb & 0xFFFFFF;
    pio_pal_dirty = true;
#endif
}

uint32_t vid_gfx_palette_get(int i) {
    const uint16_t c = gpal[i & 255];
    const uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

const uint32_t *vid_font_rows(uint32_t cp) { return &font_bits[(uint32_t)vid_glyph(cp) * VID_FONT_H]; }

uint32_t vid_gfx_misses(void) { return rc_miss; }

uint32_t vid_frame(void) { return frames; }
void vid_wait_frame(void) {
    const uint32_t f = frames;
    while (frames == f) tight_loop_contents();
}
