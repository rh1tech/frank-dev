/* clock.c: an analog clock from the board's RTC, 640x480 in 16 colours, on two
 * buffers, with a tick every second. A key ends it. */
#include <fk.h>
#include <math.h>
#include <stdio.h>

#define CX 320
#define CY 250
#define R 200

static void hand(double turns, int len, int width, int colour) {
    const double a = turns * 2 * 3.14159265 - 3.14159265 / 2;
    const int x = CX + (int)(cos(a) * len), y = CY + (int)(sin(a) * len);
    for (int w = -width; w <= width; w++)
        for (int v = -width; v <= width; v++) fk_gfx_line(CX + w, CY + v, x + w, y + v, colour);
}

int main(void) {
    if (!fk_gfx_open(640, 480, 4)) return printf("no graphics mode\n"), 1;
    const unsigned pal[16] = {0x101828, 0x203048, 0x3A4A6A, 0x6A7A9A, 0xC0C8D8, 0xFFFFFF, 0xFF4040, 0xFFC040,
                              0x40A0FF, 0x80E080, 0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 16; i++) fk_gfx_palette(i, pal[i]);
    fk_gfx_double();
    fk_audio_open(22050);
    static const char *days[] = {"January", "February", "March", "April", "May", "June", "July",
                                 "August", "September", "October", "November", "December"};
    int last_sec = -1;
    fk_key_t k;
    while (!fk_key_get(&k)) {
        fk_time_t t;
        if (fk_rtc_get(&t)) t = (fk_time_t){2026, 1, 1, 0, 0, 0};
        if (t.sec != last_sec && last_sec >= 0) {     /* tick: a short click into the stream */
            short click[2 * 200];
            for (int i = 0; i < 200; i++) click[2 * i] = click[2 * i + 1] = (short)(i < 40 ? ((i / 4) & 1 ? 4000 : -4000) : 0);
            if (fk_audio_free() >= 200) fk_audio_write(click, 200);
        }
        last_sec = t.sec;
        const double frac = (fk_time_us() % 1000000ull) / 1e6;
        fk_gfx_clear(0);
        for (int r = R + 14; r > R; r--) fk_gfx_circle(CX, CY, r, r > R + 8 ? 2 : 3);
        fk_gfx_disc(CX, CY, R, 1);
        for (int m = 0; m < 60; m++) {                  /* the dial */
            const double a = m * 3.14159265 / 30;
            const int r1 = m % 5 ? R - 10 : R - 24;
            fk_gfx_line(CX + (int)(sin(a) * r1), CY - (int)(cos(a) * r1), CX + (int)(sin(a) * (R - 4)),
                        CY - (int)(cos(a) * (R - 4)), m % 5 ? 3 : 4);
        }
        for (int h = 1; h <= 12; h++) {
            char n[4];
            snprintf(n, sizeof n, "%d", h);
            const double a = h * 3.14159265 / 6;
            fk_gfx_text(CX + (int)(sin(a) * (R - 44)) - (h > 9 ? 8 : 4), CY - (int)(cos(a) * (R - 44)) - 8, n, 4, -1);
        }
        hand((t.hour % 12 + t.min / 60.0) / 12.0, R - 90, 3, 4);
        hand((t.min + t.sec / 60.0) / 60.0, R - 40, 2, 5);
        hand((t.sec + frac) / 60.0, R - 20, 0, 6);
        fk_gfx_disc(CX, CY, 8, 6);
        char top[64];
        snprintf(top, sizeof top, "%d %s %d   %02d:%02d:%02d", t.day, days[(t.mon + 11) % 12], t.year, t.hour, t.min, t.sec);
        fk_gfx_text(320 - 4 * 25, 10, top, 7, -1);
        fk_gfx_flip();
    }
    fk_gfx_close();
    return 0;
}
