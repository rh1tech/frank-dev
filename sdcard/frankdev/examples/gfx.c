/* gfx.c: every graphics mode in turn, with lines, circles, text, colour bars
 * and a ball bouncing on two buffers. A key shows the next mode, Esc ends.
 * "run gfx.c auto": the next mode every three seconds, no keys. */
#include <fk.h>
#include <stdio.h>
#include <string.h>

static const struct { int w, h, bpp; } modes[] = {
    {320, 240, 8}, {320, 240, 16}, {640, 480, 1}, {640, 480, 2}, {640, 480, 4},
    {640, 480, 8}, {800, 600, 1}, {800, 600, 2}, {800, 600, 4},
};
static const unsigned ega[16] = {
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
};

static int colours(int bpp) { return bpp == 16 ? 0 : 1 << bpp; }

/* colour k of n, as the mode has it */
static int col(const fk_gfx_info_t *g, int k) {
    if (g->bpp == 16) {
        const unsigned c = ega[k & 15];
        return (int)(((c >> 19) & 31) | ((c >> 11) & 31) << 5 | ((c >> 3) & 31) << 10);
    }
    return k % colours(g->bpp);
}

static void scene(const fk_gfx_info_t *g, int bx, int by, int r) {
    const int n = g->bpp == 16 ? 16 : colours(g->bpp) > 16 ? 16 : colours(g->bpp);
    const int bg = g->bpp == 1 ? 0 : col(g, 1), fg = col(g, g->bpp == 1 ? 1 : 15);
    fk_gfx_clear(bg);
    const int bw = g->w / n;
    for (int k = 0; k < n; k++) fk_gfx_fill(k * bw, 0, bw, g->h / 8, col(g, k));
    if (g->bpp == 8)                        /* the 256-colour ramp */
        for (int x = 0; x < g->w; x++) fk_gfx_line(x, g->h / 8, x, g->h / 8 + g->h / 16, 16 + x * 240 / g->w);
    for (int k = 0; k <= 16; k++)
        fk_gfx_line(0, g->h - 1, k * (g->w - 1) / 16, g->h / 4, col(g, k % n ? k % n : 1));
    fk_gfx_rect(4, 4, g->w - 8, g->h - 8, fg);
    fk_gfx_circle(g->w * 3 / 4, g->h / 2, g->h / 6, fg);
    fk_gfx_disc(bx, by, r, col(g, g->bpp == 1 ? 1 : 14));
    char t[64];
    snprintf(t, sizeof t, " %dx%d, %d bits%s ", g->w, g->h, g->bpp, g->psram ? ", PSRAM" : "");
    fk_gfx_text(16, g->h / 4 - 24, t, fg, g->bpp == 1 ? 0 : col(g, 4));
    fk_gfx_text(16, g->h / 4 - 8, "frank-dev: Привет, Ελλάδα", fg, -1);
}

int main(int argc, char **argv) {
    const int autorun = argc > 1 && !strcmp(argv[1], "auto");
    char report[10][64];
    int nrep = 0;
    for (unsigned m = 0; m < sizeof modes / sizeof modes[0]; m++) {
        if (!fk_gfx_open(modes[m].w, modes[m].h, modes[m].bpp)) {
            snprintf(report[nrep++], 64, "%dx%dx%d: no", modes[m].w, modes[m].h, modes[m].bpp);
            continue;
        }
        for (int i = 0; i < 16; i++) fk_gfx_palette(i, ega[i]);
        for (int i = 16; i < 256; i++) fk_gfx_palette(i, (unsigned)((i - 16) * 255 / 239) << 8 | (unsigned)(255 - (i - 16) * 255 / 239));
        if (modes[m].bpp == 1) fk_gfx_palette(1, 0x55FF55);
        fk_gfx_info_t g;
        fk_gfx_info(&g);
        const int two = fk_gfx_double() != 0;
        fk_gfx_info(&g);
        int bx = g.w / 2, by = g.h / 2, vx = g.w / 100 + 1, vy = g.h / 120 + 1;
        const int r = g.h / 20;
        unsigned frames = 0;
        const unsigned long long t0 = fk_time_us();
        fk_key_t k;
        int quit = 0;
        for (;;) {
            fk_gfx_info(&g);
            scene(&g, bx, by, r);
            if (two) fk_gfx_flip();
            else fk_gfx_vsync();
            frames++;
            bx += vx, by += vy;
            if (bx < r || bx > g.w - r) vx = -vx;
            if (by < g.h / 4 + r || by > g.h - r) vy = -vy;
            if (autorun && fk_time_us() - t0 > 3000000) break;
            if (!autorun && fk_key_get(&k)) {
                quit = k.code == FK_KEY_ESC;
                break;
            }
        }
        const unsigned long long t = fk_time_us() - t0;
        snprintf(report[nrep++], 64, "%dx%dx%d: %s%s, %u.%u frames a second", g.w, g.h, g.bpp,
                 g.psram ? "PSRAM" : "SRAM", two ? ", two buffers" : "",
                 (unsigned)(frames * 1000000ull / t), (unsigned)(frames * 10000000ull / t % 10));
        fk_gfx_close();
        if (quit) break;
    }
    for (int i = 0; i < nrep; i++) printf("%s\n", report[i]);
    return 0;
}
