/* stars.c: flying through a field of stars, 640x480 in 16 colours on two
 * buffers. Arrows steer, a key ends it. */
#include <fk.h>
#include <stdio.h>
#include <stdlib.h>

#define N 900
static int sx[N], sy[N], sz[N];

int main(void) {
    if (!fk_gfx_open(640, 480, 4)) return printf("no graphics mode\n"), 1;
    for (int i = 0; i < 16; i++) fk_gfx_palette(i, (unsigned)(i * 17) * 0x010101u);
    fk_gfx_palette(1, 0x000010);
    fk_gfx_double();
    srand(7);
    for (int i = 0; i < N; i++) sx[i] = rand() % 4000 - 2000, sy[i] = rand() % 3000 - 1500, sz[i] = 1 + rand() % 1000;
    int vx = 0, vy = 0;
    unsigned frames = 0;
    const unsigned long long t0 = fk_time_us();
    for (;;) {
        fk_key_t k;
        if (fk_key_get(&k)) {
            if (k.code == FK_KEY_LEFT) vx += 4;
            else if (k.code == FK_KEY_RIGHT) vx -= 4;
            else if (k.code == FK_KEY_UP) vy += 4;
            else if (k.code == FK_KEY_DOWN) vy -= 4;
            else break;
        }
        fk_gfx_clear(1);
        for (int i = 0; i < N; i++) {
            sz[i] -= 8, sx[i] += vx, sy[i] += vy;
            if (sz[i] <= 1) sz[i] = 1000, sx[i] = rand() % 4000 - 2000, sy[i] = rand() % 3000 - 1500;
            const int x = 320 + sx[i] * 256 / sz[i], y = 240 + sy[i] * 256 / sz[i];
            if (x < 0 || x >= 639 || y < 0 || y >= 479) { sz[i] = 1; continue; }
            const int c = 15 - sz[i] * 13 / 1000;
            fk_gfx_pixel(x, y, c);
            if (sz[i] < 300) fk_gfx_pixel(x + 1, y, c), fk_gfx_pixel(x, y + 1, c), fk_gfx_pixel(x + 1, y + 1, c);
        }
        fk_gfx_text(8, 8, "frank-dev: arrows steer", 9, -1);
        fk_gfx_flip();
        frames++;
    }
    const unsigned long long t = fk_time_us() - t0;
    fk_gfx_close();
    printf("stars: %u frames a second\n", (unsigned)(frames * 1000000ull / t));
    return 0;
}
