/* plasma.c: sine waves summed into colour, with the palette turning, 320x240x8.
 * A key ends it. */
#include <fk.h>
#include <math.h>
#include <stdio.h>

#define W 320
#define H 240
static unsigned char sinus[512];

int main(void) {
    unsigned char *fb = fk_gfx_open(W, H, 8);
    if (!fb) return printf("no graphics mode\n"), 1;
    for (int i = 0; i < 512; i++) sinus[i] = (unsigned char)(128 + 127 * sin(i * 3.14159265 / 128));
    unsigned frames = 0;
    const unsigned long long t0 = fk_time_us();
    fk_key_t k;
    while (!fk_key_get(&k)) {
        const int t = (int)frames;
        /* the palette turns: the picture only moves slowly, the colours fly */
        for (int i = 0; i < 256; i++) {
            const int r = sinus[(i + t * 2) & 255], g = sinus[(i * 2 + t + 85) & 255], b = sinus[(i + 170 - t) & 255];
            fk_gfx_palette(i, (unsigned)(r << 16 | g << 8 | b));
        }
        const int a = t & 255, b = (t * 3) & 255;
        for (int y = 0; y < H; y++) {
            unsigned char *d = fb + y * W;
            const int sy = sinus[(y + a) & 255] + sinus[(y * 2 + b) & 255];
            for (int x = 0; x < W; x++) d[x] = (unsigned char)((sinus[(x + b) & 255] + sinus[(x + y + a) & 255] + sy) >> 2);
        }
        fk_gfx_vsync();
        frames++;
    }
    const unsigned long long t = fk_time_us() - t0;
    fk_gfx_close();
    printf("plasma: %u frames, %u a second\n", frames, (unsigned)(frames * 1000000ull / t));
    return 0;
}
