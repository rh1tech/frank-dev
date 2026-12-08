/*
 * frank-dev — pictures (see media.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The file is read whole into PSRAM and stb_image decodes it there (PNG,
 * JPEG baseline and progressive, BMP, GIF's first frame, TGA). A JPEG whose
 * pixels would not fit is decoded by picojpeg at an eighth of its size (each
 * 8x8 block's average: a 12-megapixel photo is 500x375 that way), as PicoMite
 * V8 shows big pictures. Either is then made to fit by averaging.
 *
 * The viewer shows it on 640x480 at 8 bits: 252 colours (6 levels of red and
 * blue, 7 of green) and Floyd-Steinberg's dithering.
 */
#include "media.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "ff.h"
#include "frank/platform.h"
#include "fs/fsx.h"
#include "kbd/kbd.h"
#include "sys/sys.h"
#include "video/vid.h"

/* stb_image: its memory in PSRAM, no stdio, the formats wanted */
static void *ps_realloc(void *p, size_t old, size_t n) {
    void *q = frank_psram_malloc(n ? n : 1);
    if (q && p) memcpy(q, p, old < n ? old : n);
    free(p);
    return q;
}
#define STBI_MALLOC(n) frank_psram_malloc(n)
#define STBI_REALLOC_SIZED(p, o, n) ps_realloc(p, o, n)
#define STBI_FREE(p) free(p)
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_THREAD_LOCALS
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_ONLY_TGA
#define STBI_ASSERT(x) ((void)0)
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include "stb_image.h"
#pragma GCC diagnostic pop

#include "picojpeg.h"

#define MAX_FILE (6u * 1024u * 1024u)
#define KEEP_FREE (1024u * 1024u)       /* PSRAM a decode leaves for the rest */

static char err[64];
static void set_err(const char *m) {
    strncpy(err, m, sizeof err - 1);
    err[sizeof err - 1] = 0;
}
const char *image_error(void) { return err; }

bool image_is(const char *path) {
    const char *d = strrchr(path, '.');
    if (!d) return false;
    static const char *const ext[] = {".png", ".jpg", ".jpeg", ".bmp", ".gif", ".tga"};
    for (unsigned i = 0; i < sizeof ext / sizeof ext[0]; i++)
        if (!strcasecmp(d, ext[i])) return true;
    return false;
}

void image_free(image_t *im) {
    if (im->rgb) free(im->rgb);
    im->rgb = NULL, im->w = im->h = 0;
}

/* ---- picojpeg at an eighth: its bytes from memory ---- */
static const uint8_t *pj_data;
static uint32_t pj_left;
static unsigned char pj_need(unsigned char *buf, unsigned char size, unsigned char *got, void *ctx) {
    (void)ctx;
    const unsigned n = size < pj_left ? size : pj_left;
    memcpy(buf, pj_data, n);
    pj_data += n, pj_left -= n;
    *got = (unsigned char)n;
    return 0;
}

static int jpeg_eighth(const uint8_t *data, uint32_t len, image_t *im) {
    pjpeg_image_info_t info;
    pj_data = data, pj_left = len;
    if (pjpeg_decode_init(&info, pj_need, NULL, 1)) {
        set_err("a JPEG too big that picojpeg cannot read (progressive?)");
        return -1;
    }
    /* reduce mode: one pixel an MCU's block, so the picture is (w/8, h/8) */
    const int w = (info.m_width + 7) / 8, h = (info.m_height + 7) / 8;
    uint8_t *rgb = frank_psram_malloc((size_t)w * h * 3);
    if (!rgb) {
        set_err("no memory for the picture");
        return -1;
    }
    memset(rgb, 0, (size_t)w * h * 3);
    const int bx = info.m_MCUWidth / 8, by = info.m_MCUHeight / 8;   /* blocks across and down an MCU */
    for (int my = 0; my < info.m_MCUSPerCol; my++) {
        for (int mx = 0; mx < info.m_MCUSPerRow; mx++) {
            if (pjpeg_decode_mcu()) {
                free(rgb);
                set_err("the JPEG is damaged");
                return -1;
            }
            for (int y = 0; y < by; y++)
                for (int x = 0; x < bx; x++) {
                    const int px = mx * bx + x, py = my * by + y;
                    if (px >= w || py >= h) continue;
                    const int k = y * 128 + x * 64;     /* (picojpeg's layout: jpg2tga.c) */
                    uint8_t *o = &rgb[((size_t)py * w + px) * 3];
                    if (info.m_comps == 1) o[0] = o[1] = o[2] = info.m_pMCUBufR[0];
                    else o[0] = info.m_pMCUBufR[k], o[1] = info.m_pMCUBufG[k], o[2] = info.m_pMCUBufB[k];
                }
        }
        frank_watchdog_feed();
    }
    im->w = w, im->h = h, im->rgb = rgb;
    return 0;
}

/* smaller by averaging, to fit (mw, mh) */
static int shrink(image_t *im, int mw, int mh) {
    if ((!mw || im->w <= mw) && (!mh || im->h <= mh)) return 0;
    int w = im->w, h = im->h;
    if (mw && w > mw) h = (int)((int64_t)h * mw / w), w = mw;
    if (mh && h > mh) w = (int)((int64_t)w * mh / h), h = mh;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    uint8_t *o = frank_psram_malloc((size_t)w * h * 3);
    if (!o) {
        set_err("no memory to make it smaller");
        return -1;
    }
    for (int y = 0; y < h; y++) {
        const int y0 = (int)((int64_t)y * im->h / h), y1 = (int)((int64_t)(y + 1) * im->h / h);
        for (int x = 0; x < w; x++) {
            const int x0 = (int)((int64_t)x * im->w / w), x1 = (int)((int64_t)(x + 1) * im->w / w);
            uint32_t s[3] = {0, 0, 0}, n = 0;
            for (int yy = y0; yy < (y1 > y0 ? y1 : y0 + 1); yy++)
                for (int xx = x0; xx < (x1 > x0 ? x1 : x0 + 1); xx++) {
                    const uint8_t *p = &im->rgb[((size_t)yy * im->w + xx) * 3];
                    s[0] += p[0], s[1] += p[1], s[2] += p[2], n++;
                }
            uint8_t *d = &o[((size_t)y * w + x) * 3];
            d[0] = (uint8_t)(s[0] / n), d[1] = (uint8_t)(s[1] / n), d[2] = (uint8_t)(s[2] / n);
        }
        if (!(y & 15)) frank_watchdog_feed();
    }
    free(im->rgb);
    im->rgb = o, im->w = w, im->h = h;
    return 0;
}

int image_load(const char *path, int max_w, int max_h, image_t *im) {
    memset(im, 0, sizeof *im);
    err[0] = 0;
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) {
        set_err("cannot be opened");
        return -1;
    }
    const uint32_t len = (uint32_t)f_size(&f);
    if (len > MAX_FILE || len < 8) {
        f_close(&f);
        set_err(len < 8 ? "too short for a picture" : "a file over 6 MB");
        return -1;
    }
    uint8_t *data = frank_psram_malloc(len);
    if (!data) {
        f_close(&f);
        set_err("no memory for the file");
        return -1;
    }
    UINT got = 0;
    uint8_t *chunk = frank_sram_malloc(4096);
    bool ok = chunk != NULL;
    for (uint32_t at = 0; ok && at < len;) {                /* through SRAM: the card's driver and PSRAM */
        const UINT k = len - at < 4096 ? len - at : 4096;
        ok = f_read(&f, chunk, k, &got) == FR_OK && got == k;
        if (ok) memcpy(data + at, chunk, k), at += k;
        frank_watchdog_feed();
    }
    free(chunk);
    f_close(&f);
    if (!ok) {
        free(data);
        set_err("cannot be read");
        return -1;
    }
    int w, h, n, r = -1;
    if (!stbi_info_from_memory(data, (int)len, &w, &h, &n)) {
        set_err(stbi_failure_reason() ? stbi_failure_reason() : "not a picture");
    } else if ((uint64_t)w * h * 3 + KEEP_FREE <= frank_psram_free() && (uint64_t)w * h <= 16u * 1024 * 1024) {
        im->rgb = stbi_load_from_memory(data, (int)len, &im->w, &im->h, &n, 3);
        if (im->rgb) r = 0;
        else set_err(stbi_failure_reason() ? stbi_failure_reason() : "cannot be decoded");
    } else if (data[0] == 0xFF && data[1] == 0xD8) {
        r = jpeg_eighth(data, len, im);
    } else {
        set_err("too big for the memory");
    }
    free(data);
    if (!r) r = shrink(im, max_w, max_h);
    if (r) image_free(im);
    return r;
}

/* ---- the viewer ---- */

#define VW 640
#define VH 480

static const uint8_t lv6[6] = {0, 51, 102, 153, 204, 255};
static const uint8_t lv7[7] = {0, 42, 85, 127, 170, 212, 255};

static void palette(void) {
    for (int r = 0; r < 6; r++)
        for (int g = 0; g < 7; g++)
            for (int b = 0; b < 6; b++)
                vid_gfx_palette(r * 42 + g * 6 + b, (uint32_t)lv6[r] << 16 | (uint32_t)lv7[g] << 8 | lv6[b]);
    for (int i = 252; i < 256; i++) vid_gfx_palette(i, 0);
}

static int near6(int v) { return v <= 0 ? 0 : v >= 255 ? 5 : (v + 25) / 51; }
static int near7(int v) { return v <= 0 ? 0 : v >= 255 ? 6 : (v * 6 + 127) / 255; }
static int clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

/* the picture, centred, dithered onto the 252 colours */
static void show(const image_t *im) {
    const vid_gfx_t *g = vid_gfx();
    const int ox = (VW - im->w) / 2, oy = (VH - im->h) / 2;
    int16_t *e0 = calloc((size_t)(im->w + 2) * 3, sizeof *e0), *e1 = calloc((size_t)(im->w + 2) * 3, sizeof *e1);
    for (int y = 0; y < VH; y++) {
        vid_gfx_pace();
        uint8_t *row = g->fb + (size_t)y * g->pitch;
        memset(row, 0, VW);
        if (y < oy || y >= oy + im->h || !e0 || !e1) continue;
        const uint8_t *s = &im->rgb[(size_t)(y - oy) * im->w * 3];
        memset(e1, 0, (size_t)(im->w + 2) * 3 * sizeof *e1);
        for (int x = 0; x < im->w; x++) {
            int16_t *e = &e0[(x + 1) * 3];
            const int r = clamp(s[x * 3] + e[0] / 16), gg = clamp(s[x * 3 + 1] + e[1] / 16),
                      b = clamp(s[x * 3 + 2] + e[2] / 16);
            const int ir = near6(r), ig = near7(gg), ib = near6(b);
            row[ox + x] = (uint8_t)(ir * 42 + ig * 6 + ib);
            const int er = r - lv6[ir], eg = gg - lv7[ig], eb = b - lv6[ib];
            const int q[3] = {er, eg, eb};
            for (int c = 0; c < 3; c++) {
                e0[(x + 2) * 3 + c] += (int16_t)(q[c] * 7);
                e1[x * 3 + c] += (int16_t)(q[c] * 3);
                e1[(x + 1) * 3 + c] += (int16_t)(q[c] * 5);
                e1[(x + 2) * 3 + c] += (int16_t)q[c];
            }
        }
        int16_t *t = e0;
        e0 = e1, e1 = t;
        if (!(y & 31)) frank_watchdog_feed();
    }
    free(e0);
    free(e1);
}

/* the folder's pictures, sorted; the index of `name` in it */
static int siblings(const char *path, fsx_list_t *l) {
    char dir[FSX_PATH];
    strcpy(dir, path);
    fsx_parent(dir);
    if (fsx_list_read(l, dir, false) != FR_OK) return -1;
    fsx_list_sort(l, FSX_BY_NAME);
    int at = -1, k = 0;
    for (int i = 0; i < l->n; i++)
        if (!(l->e[i].attr & AM_DIR) && image_is(l->e[i].name)) {
            l->e[k++] = l->e[i];
            if (!strcmp(l->e[i].name, fsx_name(path))) at = k - 1;
        }
    l->n = k;
    return at;
}

void image_view(const char *path) {
    char cur[FSX_PATH];
    strcpy(cur, path);
    fsx_list_t l = {0};
    int at = siblings(cur, &l);
    if (!vid_gfx_open(VW, VH, 8)) return;
    palette();
    for (;;) {
        image_t im;
        if (image_load(cur, VW, VH, &im) == 0) {
            /* a small picture twice as big when it fits */
            if (im.w * 2 <= VW && im.h * 2 <= VH) {
                uint8_t *d = frank_psram_malloc((size_t)im.w * im.h * 12);
                if (d) {
                    for (int y = 0; y < im.h * 2; y++)
                        for (int x = 0; x < im.w * 2; x++)
                            memcpy(&d[((size_t)y * im.w * 2 + x) * 3], &im.rgb[((size_t)(y / 2) * im.w + x / 2) * 3], 3);
                    free(im.rgb);
                    im.rgb = d, im.w *= 2, im.h *= 2;
                }
            }
            show(&im);
            image_free(&im);
        } else {
            const vid_gfx_t *g = vid_gfx();
            memset(g->fb, 0, (size_t)g->pitch * g->h);
            printf("image: %s: %s\n", cur, image_error());
        }
        kbd_key_t k;
        int step = 0;
        while (!step) {
            sys_key(&k, -1);
            if (k.code == KEY_ESC || k.code == KEY_ENTER || k.code == 'q') step = 99;
            else if (k.code == KEY_PGDN || k.code == ' ' || k.code == KEY_RIGHT || k.code == KEY_DOWN) step = 1;
            else if (k.code == KEY_PGUP || k.code == KEY_BS || k.code == KEY_LEFT || k.code == KEY_UP) step = -1;
            else if (k.code == KEY_HOME) step = -1000;
            else if (k.code == KEY_END) step = 1000;
        }
        if (step == 99 || at < 0 || l.n < 2) break;
        at += step;
        at = at < 0 ? 0 : at >= l.n ? l.n - 1 : at;
        char dir[FSX_PATH];
        strcpy(dir, path);
        fsx_parent(dir);
        fsx_join(dir, l.e[at].name, cur);
    }
    fsx_list_free(&l);
    vid_gfx_close();
}

/* ---- programs: fk_image_load, fk_image_draw ---- */

#include "api/prog.h"
extern char prog_cwd[];

/* RGB888 in the program's heap (free() it, or it goes when the program ends), or NULL */
static void *fk_image_load(const char *path, int max_w, int max_h, int *w, int *h) {
    char full[FSX_PATH];
    fsx_join(prog_cwd, path, full);
    image_t im;
    if (image_load(full, max_w, max_h, &im)) return NULL;
    const size_t n = (size_t)im.w * im.h * 3;
    void *p = heap_alloc(&prog_heap, n);
    if (p) {
        memcpy(p, im.rgb, n);
        if (w) *w = im.w;
        if (h) *h = im.h;
    }
    image_free(&im);
    return p;
}

/* the nearest of the palette's colours, by 12-bit RGB, found once each */
static uint8_t near_cache[4096] FRANK_PSRAM_BSS;
static bool near_known[4096] FRANK_PSRAM_BSS;
static unsigned near_ncol;
static uint8_t nearest(const uint8_t *rgb) {
    const unsigned key = (unsigned)(rgb[0] >> 4) << 8 | (unsigned)(rgb[1] >> 4) << 4 | rgb[2] >> 4;
    if (near_known[key]) return near_cache[key];
    unsigned best = 0, bd = ~0u;
    for (unsigned i = 0; i < near_ncol; i++) {
        const uint32_t c = vid_gfx_palette_get((int)i);
        const int dr = (int)(c >> 16) - rgb[0], dg = (int)((c >> 8) & 255) - rgb[1], db = (int)(c & 255) - rgb[2];
        const unsigned d = (unsigned)(dr * dr * 3 + dg * dg * 4 + db * db * 2);
        if (d < bd) bd = d, best = i;
    }
    near_known[key] = true;
    return near_cache[key] = (uint8_t)best;
}

/* the picture onto the graphics screen at (x, y), made to fit max_w x max_h
 * (0: the screen's); in the 16-bit mode as it is, else in the palette's
 * nearest colours. 0, or -1 (no graphics mode, not a picture) */
static int fk_image_draw(const char *path, int x, int y, int max_w, int max_h) {
    const vid_gfx_t *g = vid_gfx();
    if (!g) return -1;
    char full[FSX_PATH];
    fsx_join(prog_cwd, path, full);
    image_t im;
    if (image_load(full, max_w ? max_w : g->w, max_h ? max_h : g->h, &im)) return -1;
    near_ncol = g->bpp >= 8 ? 256 : 1u << g->bpp;
    memset(near_known, 0, sizeof near_known);
    for (int yy = 0; yy < im.h; yy++) {
        const int sy = y + yy;
        if (sy < 0 || sy >= g->h) continue;
        if (g->psram) vid_gfx_pace();
        uint8_t *row = g->fb + (size_t)sy * g->pitch;
        for (int xx = 0; xx < im.w; xx++) {
            const int sx = x + xx;
            if (sx < 0 || sx >= g->w) continue;
            const uint8_t *p = &im.rgb[((size_t)yy * im.w + xx) * 3];
            if (g->bpp == 16) ((uint16_t *)row)[sx] = (uint16_t)(p[0] >> 3 | (p[1] >> 3) << 5 | (p[2] >> 3) << 10);
            else {
                const unsigned c = nearest(p);
                switch (g->bpp) {
                    case 8: row[sx] = (uint8_t)c; break;
                    case 4: row[sx >> 1] = (sx & 1) ? (uint8_t)((row[sx >> 1] & 0xF0) | c) : (uint8_t)((row[sx >> 1] & 0x0F) | c << 4); break;
                    case 2: { const int sh = 6 - 2 * (sx & 3); row[sx >> 2] = (uint8_t)((row[sx >> 2] & ~(3 << sh)) | c << sh); break; }
                    default: { const int sh = 7 - (sx & 7); row[sx >> 3] = (uint8_t)((row[sx >> 3] & ~(1 << sh)) | (c & 1) << sh); }
                }
            }
        }
        if (!(yy & 31)) prog_service();
    }
    image_free(&im);
    return 0;
}

#define X(n, f) {n, (void *)(f)},
const struct { const char *name; void *addr; } image_exports[] = {
    X("fk_image_load", fk_image_load) X("fk_image_draw", fk_image_draw)
};
#undef X
const unsigned image_exports_n = sizeof image_exports / sizeof image_exports[0];
