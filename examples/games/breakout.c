/* breakout.c: bat, ball and bricks, 320x240 in 256 colours on two buffers.
 * Left/Right (held) move the bat, Space launches, Esc ends. */
#include <fk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 320
#define H 240
#define BCOLS 14
#define BROWS 7
#define BW 20
#define BH 8
#define BX0 20
#define BY0 30

static int bricks[BROWS][BCOLS];
static int score, lives, level;

#define RATE 22050
static unsigned tone_hz, tone_left, phase;
static void sfx(unsigned hz, unsigned ms) { tone_hz = hz, tone_left = RATE * ms / 1000, phase = 0; }
static void sound(void) {
    static short buf[2 * 256];
    unsigned n = fk_audio_free();
    if (n > 256) n = 256;
    for (unsigned i = 0; i < n; i++) {
        short v = 0;
        if (tone_left) v = (phase++ / (RATE / 2 / tone_hz)) & 1 ? 2000 : -2000, tone_left--;
        buf[2 * i] = buf[2 * i + 1] = v;
    }
    if (n) fk_audio_write(buf, n);
}

/* sparks where a brick breaks */
#define NP 64
static struct { int x, y, vx, vy, life, c; } sp[NP];
static void sparks(int x, int y, int c) {
    for (int i = 0, n = 0; i < NP && n < 12; i++)
        if (sp[i].life <= 0) sp[i].x = x << 4, sp[i].y = y << 4, sp[i].vx = rand() % 64 - 32, sp[i].vy = rand() % 64 - 48,
                             sp[i].life = 20 + rand() % 20, sp[i].c = c, n++;
}

static void new_wall(void) {
    for (int r = 0; r < BROWS; r++)
        for (int c = 0; c < BCOLS; c++) bricks[r][c] = 1 + r;
}

int main(void) {
    if (!fk_gfx_open(W, H, 8)) return printf("no graphics mode\n"), 1;
    static const unsigned rows[BROWS + 1] = {0, 0xFF4040, 0xFF9030, 0xFFE040, 0x50E050, 0x40C0FF, 0x6060FF, 0xC060FF};
    for (int i = 1; i <= BROWS; i++) fk_gfx_palette(i, rows[i]);
    fk_gfx_palette(0, 0x000010);
    fk_gfx_palette(20, 0xFFFFFF);
    fk_gfx_palette(21, 0x808890);
    fk_gfx_palette(22, 0x202840);
    fk_gfx_double();
    fk_audio_open(RATE);
    srand((unsigned)fk_time_us());
    int left = 0, right = 0;
    score = 0, lives = 3, level = 1;
    new_wall();
    int bat = W / 2, stuck = 1, bx = 0, by = 0, vx = 0, vy = 0;   /* the ball in 1/16 pixels */
    for (;;) {
        fk_keyev_t e;
        while (fk_key_event(&e)) {
            if (e.hid == 0x29 && e.down) goto out;                  /* Esc */
            if (e.hid == 0x50) left = e.down;
            if (e.hid == 0x4F) right = e.down;
            if (e.hid == 0x2C && e.down && stuck) stuck = 0, vx = (rand() % 2 ? 1 : -1) * (24 + level * 2), vy = -(36 + level * 4);
        }
        fk_key_t k;
        while (fk_key_get(&k)) {}                                   /* the typed keys are not wanted */
        bat += (right - left) * 5;
        if (bat < 20) bat = 20;
        if (bat > W - 20) bat = W - 20;
        if (stuck) bx = bat << 4, by = (H - 22) << 4;
        else {
            bx += vx, by += vy;
            const int x = bx >> 4, y = by >> 4;
            if (x < 3 || x > W - 4) vx = -vx, bx += vx, sfx(300, 10);
            if (y < 14) vy = -vy, by += vy, sfx(300, 10);
            if (vy > 0 && y >= H - 22 && y <= H - 18 && x > bat - 22 && x < bat + 22) {
                vy = -vy, vx += (x - bat) * 2, sfx(500, 15);
                if (vx > 70) vx = 70;
                if (vx < -70) vx = -70;
            }
            if (y > H) {
                lives--, stuck = 1, sfx(110, 300);
                if (!lives) {
                    score = 0, lives = 3, level = 1;
                    new_wall();
                }
            }
            const int c = (x - BX0) / BW, r = (y - BY0) / BH;
            if (x >= BX0 && y >= BY0 && c < BCOLS && r < BROWS && bricks[r][c]) {
                sparks(x, y, bricks[r][c]);
                bricks[r][c] = 0, vy = -vy, score += 10 * (BROWS - r), sfx(700 + 80 * (BROWS - r), 30);
                int left_over = 0;
                for (int i = 0; i < BROWS * BCOLS; i++) left_over |= bricks[i / BCOLS][i % BCOLS];
                if (!left_over) level++, new_wall(), stuck = 1, sfx(1200, 300);
            }
        }
        /* the picture */
        fk_gfx_clear(0);
        fk_gfx_rect(0, 10, W, H - 10, 22);
        for (int r = 0; r < BROWS; r++)
            for (int c = 0; c < BCOLS; c++)
                if (bricks[r][c]) fk_gfx_fill(BX0 + c * BW, BY0 + r * BH, BW - 2, BH - 2, bricks[r][c]);
        for (int i = 0; i < NP; i++)
            if (sp[i].life > 0) {
                sp[i].x += sp[i].vx, sp[i].y += sp[i].vy, sp[i].vy += 4, sp[i].life--;
                fk_gfx_pixel(sp[i].x >> 4, sp[i].y >> 4, sp[i].c);
            }
        fk_gfx_fill(bat - 20, H - 18, 40, 5, 21);
        fk_gfx_fill(bat - 18, H - 18, 36, 2, 20);
        fk_gfx_disc(bx >> 4, by >> 4, 3, 20);
        char t[64];
        snprintf(t, sizeof t, "SCORE %05d   LIVES %d   LEVEL %d", score, lives, level);
        fk_gfx_text(8, -2, t, 20, -1);
        if (stuck) fk_gfx_text(W / 2 - 64, H / 2, "Space: launch", 20, -1);
        sound();
        fk_gfx_flip();
    }
out:
    fk_gfx_close();
    return 0;
}
