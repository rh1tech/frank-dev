/* fire.c: the demoscene's fire, 320x240 in 256 colours. A key ends it. */
#include <fk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 320
#define H 240
static unsigned char heat[(H + 2) * W];

int main(void) {
    unsigned char *fb = fk_gfx_open(W, H, 8);
    if (!fb) return printf("no graphics mode\n"), 1;
    /* black, red, orange, yellow, white */
    for (int i = 0; i < 256; i++) {
        int r = i * 3, g = i * 3 - 256, b = i * 3 - 512;
        r = r > 255 ? 255 : r, g = g < 0 ? 0 : g > 255 ? 255 : g, b = b < 0 ? 0 : b > 255 ? 255 : b;
        fk_gfx_palette(i, (unsigned)(r << 16 | g << 8 | b));
    }
    fk_gfx_clear(0);
    fk_gfx_text(76, 12, "frank-dev: fire, 320x240x8", 255, -1);
    unsigned seed = 12345, frames = 0;
    const unsigned long long t0 = fk_time_us();
    fk_key_t k;
    while (!fk_key_get(&k)) {
        /* new embers on the two bottom rows */
        unsigned char *bottom = heat + H * W;
        for (int x = 0; x < 2 * W; x++) {
            seed = seed * 1103515245u + 12345u;
            bottom[x] = (seed >> 24) > 100 ? 255 : 0;
        }
        /* every cell: the mean of the four below it, a little cooler (not the
         * title's rows: the flames do not reach them) */
        for (int y = 40; y < H; y++) {
            unsigned char *row = heat + y * W, *d = fb + y * W;
            const unsigned char *b1 = row + W, *b2 = row + 2 * W;
            for (int x = 1; x < W - 1; x++) {
                int v = (b1[x - 1] + b1[x] + b1[x + 1] + b2[x]) >> 2;
                if (v > 0) v--;
                row[x] = (unsigned char)v;
                d[x] = (unsigned char)v;
            }
        }
        frames++;
        fk_yield();
    }
    const unsigned long long t = fk_time_us() - t0;
    fk_gfx_close();
    printf("fire: %u frames, %u a second\n", frames, (unsigned)(frames * 1000000ull / t));
    return 0;
}
