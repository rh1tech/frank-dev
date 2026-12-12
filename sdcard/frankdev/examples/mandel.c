/* mandel.c: the Mandelbrot set in text cells, with floats (the FPU), and how
 * long it took. Built here with TinyCC, or on a PC with tools/fkcc -O2. */
#include <fk.h>
#include <stdio.h>
#include <time.h>

static const unsigned shades[] = {' ', 0x2591, 0x2592, 0x2593, 0x2588};

int main(void)
{
    int w = fk_text_cols(), h = fk_text_rows() - 1;
    fk_text_clear(FK_ATTR(FK_GREY, FK_BLACK));
    clock_t t0 = clock();
    long iters = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            float cr = -2.2f + 3.0f * x / w, ci = -1.2f + 2.4f * y / h;
            float zr = 0, zi = 0;
            int n = 0;
            while (n < 255 && zr * zr + zi * zi < 4.0f) {
                float t = zr * zr - zi * zi + cr;
                zi = 2.0f * zr * zi + ci;
                zr = t;
                n++;
            }
            iters += n;
            int c = n == 255 ? 0 : 1 + n % 15;
            fk_text_put(x, y, n == 255 ? ' ' : shades[1 + n % 4], FK_ATTR(c, FK_BLACK));
        }
        fk_yield();
    }
    clock_t t1 = clock();
    char s[80];
    snprintf(s, sizeof s, " %ld iterations in %lu ms ", iters, (unsigned long)(t1 - t0));
    fk_text_puts(0, h, s, FK_ATTR(FK_BLACK, FK_CYAN));
    fk_text_goto(0, h);
    return 0;
}
