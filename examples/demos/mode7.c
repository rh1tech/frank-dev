/* mode7.c: a floor in perspective that turns, by fk_gfx_span (PicoMite V8's
 * FRAMEBUFFER SPAN): each row of the screen walks the texture from its own
 * start, by its own step. Left and right turn, up and down move, Esc ends. */
#include <fk.h>
#include <math.h>
#include <stdio.h>

#define W 320
#define H 240
#define HORIZON 80
#define T 256                           /* the texture: T x T, a power of two (it wraps) */
static unsigned char tex[T * T];
static int rows[(H - HORIZON) * 6];

int main(void) {
    if (!fk_gfx_open(W, H, 8)) return printf("no graphics mode\n"), 1;
    for (int i = 0; i < 64; i++) {
        fk_gfx_palette(i, (unsigned)(i * 3) << 16 | (unsigned)(i * 2) << 8 | 40);       /* the tiles */
        fk_gfx_palette(64 + i, (unsigned)40 << 16 | (unsigned)(i * 3) << 8 | (unsigned)(i * 4));
    }
    fk_gfx_palette(200, 0x3060c0);
    for (int y = 0; y < T; y++)
        for (int x = 0; x < T; x++)
            tex[y * T + x] = (unsigned char)((((x >> 5) ^ (y >> 5)) & 1) * 64 + ((x ^ y) & 63));
    fk_gfx_double();
    double cx = 0, cy = 0, ang = 0;
    int keys[4] = {0};
    fk_keyev_t e;
    for (;;) {
        while (fk_key_event(&e)) {
            if (e.hid == 0x29) goto done;
            if (e.hid >= 0x4F && e.hid <= 0x52) keys[e.hid - 0x4F] = e.down;   /* right, left, down, up */
        }
        ang += (keys[0] - keys[1]) * 0.03 + 0.004;
        const double sp = (keys[3] - keys[2]) * 2.0 + 0.8;
        cx += cos(ang) * sp, cy += sin(ang) * sp;
        fk_gfx_fill(0, 0, W, HORIZON, 200);
        const double fx = cos(ang), fy = sin(ang), lx = -fy, ly = fx;      /* forward and left */
        for (int r = 0; r < H - HORIZON; r++) {
            const double d = 4000.0 / (r + 1);                             /* the row's distance */
            const double ux = cx + fx * d - lx * d * 0.8, uy = cy + fy * d - ly * d * 0.8;
            const double step = d * 1.6 / W;
            int *o = &rows[r * 6];
            o[0] = 0, o[1] = W;
            o[2] = (int)(ux * 65536), o[3] = (int)(uy * 65536);
            o[4] = (int)(lx * step * 65536), o[5] = (int)(ly * step * 65536);
        }
        fk_gfx_span(tex, T, T, T, HORIZON, H - HORIZON, rows, -1, 1);
        fk_gfx_flip();
    }
done:
    fk_gfx_close();
    return 0;
}
