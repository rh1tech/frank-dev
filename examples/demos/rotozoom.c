/* rotozoom.c: a picture turned and zoomed, then rippled like water, by
 * fk_gfx_rotozoom and fk_gfx_warp_v (PicoMite V8's FRAMEBUFFER AFFINE and
 * WARPV). Space switches between them, Esc ends. */
#include <fk.h>
#include <math.h>
#include <stdio.h>

#define W 320
#define H 240
static unsigned char tex[W * H];
static short dy[W];

int main(void) {
    if (!fk_gfx_open(W, H, 8)) return printf("no graphics mode\n"), 1;
    for (int i = 0; i < 256; i++)
        fk_gfx_palette(i, (unsigned)(128 + 127 * sin(i * 0.0245)) << 16 | (unsigned)(128 + 127 * sin(i * 0.0245 + 2)) << 8 |
                              (unsigned)(128 + 127 * sin(i * 0.0245 + 4)));
    for (int y = 0; y < H; y++)                 /* rings and a grid */
        for (int x = 0; x < W; x++) {
            const int dx = x - W / 2, dyy = y - H / 2;
            tex[y * W + x] = (unsigned char)((int)sqrt(dx * dx + dyy * dyy) * 4 ^ ((x & 16) ? 64 : 0) ^ ((y & 16) ? 64 : 0));
        }
    fk_gfx_double();
    int mode = 0;
    fk_key_t k;
    for (unsigned f = 0;; f++) {
        if (fk_key_get(&k)) {
            if (k.code == FK_KEY_ESC) break;
            if (k.code == ' ') mode ^= 1;
        }
        if (!mode) fk_gfx_rotozoom(tex, W, H, W, W / 2, H / 2, (int)(f * 2), 700 + (int)(500 * sin(f * 0.02)), W / 2, H / 2, -1, 1);
        else {
            for (int x = 0; x < W; x++) dy[x] = (short)(8 * sin(x * 0.06 + f * 0.15));
            fk_gfx_warp_v(tex, W, dy, -1);
        }
        fk_gfx_flip();
    }
    fk_gfx_close();
    return 0;
}
