/* road.c: a racing road with curves, by fk_gfx_warp_h (PicoMite V8's
 * FRAMEBUFFER WARPH): every screen row is a source row, picked and moved
 * across on its own. The source has each row twice, light and dark: the
 * stripes come and go as the road runs. Left and right steer, Esc ends. */
#include <fk.h>
#include <math.h>
#include <stdio.h>

#define W 320
#define H 240
#define HORIZON 100
static unsigned char src[W * H * 2];    /* rows 0..H-1 light, H..2H-1 dark */
static short dx[H], sy[H];

static void row(int y, int dark) {
    unsigned char *d = src + (y + dark * H) * W;
    if (y < HORIZON) {                  /* the sky, then hills */
        for (int x = 0; x < W; x++) d[x] = (unsigned char)(y < HORIZON - 12 - (int)(8 * sin(x * 0.05)) ? 1 : 2);
        return;
    }
    const int p = y - HORIZON;          /* 0 at the horizon */
    const int half = 4 + p * 150 / (H - HORIZON), rumble = half / 8 + 1;
    for (int x = 0; x < W; x++) {
        const int a = x - W / 2 < 0 ? W / 2 - x : x - W / 2;
        unsigned char c = dark ? 4 : 3;                         /* the grass */
        if (a < half) c = dark ? 6 : 5;                         /* the road */
        if (a >= half && a < half + rumble) c = dark ? 7 : 8;   /* the rumble strips */
        if (!dark && a < rumble / 2 + 1) c = 8;                 /* the middle line */
        d[x] = c;
    }
}

int main(void) {
    if (!fk_gfx_open(W, H, 8)) return printf("no graphics mode\n"), 1;
    static const unsigned pal[] = {0, 0x4080ff, 0x2a8a3a, 0x30b040, 0x289030, 0x707070, 0x606060, 0xd02020, 0xf0f0f0};
    for (int i = 0; i < 9; i++) fk_gfx_palette(i, pal[i]);
    for (int y = 0; y < H; y++) row(y, 0), row(y, 1);
    fk_gfx_double();
    double pos = 0, curve = 0, steer = 0;
    fk_keyev_t e;
    int left = 0, right = 0;
    unsigned frames = 0;
    for (;;) {
        while (fk_key_event(&e)) {
            if (e.hid == 0x29) goto done;               /* Esc */
            if (e.hid == 0x50) left = e.down;
            if (e.hid == 0x4F) right = e.down;
        }
        steer += (right - left) * 2.0;
        pos += 0.6;
        curve = 60 * sin(pos * 0.01) + 30 * sin(pos * 0.023);
        double x = -steer, dxx = 0;
        for (int y = H - 1; y >= 0; y--) {
            if (y < HORIZON) {
                dx[y] = (short)(curve * 0.3 - steer * 0.1);         /* the hills drift with the bends */
                sy[y] = (short)y;
                continue;
            }
            const double z = 2000.0 / (y - HORIZON + 1);            /* how far the row is */
            dxx += curve * 0.00002 * (H - y);
            x += dxx;
            dx[y] = (short)(x * (y - HORIZON) / (H - HORIZON) - 0);
            sy[y] = (short)(y + ((int)(z + pos * 4) / 40 & 1) * H);
        }
        fk_gfx_warp_h(src, W, dx, sy, -1);
        fk_gfx_flip();
        frames++;
    }
done:
    fk_gfx_close();
    printf("%u frames\n", frames);
    return 0;
}
