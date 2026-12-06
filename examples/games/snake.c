/* snake.c: eat the apples, don't bite yourself. Arrows steer, Esc ends. */
#include <fk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXLEN 2000
static int sx[MAXLEN], sy[MAXLEN], len, dir, ax, ay, W, H, score, best;
static const int dx[4] = {1, 0, -1, 0}, dy[4] = {0, 1, 0, -1};

#define RATE 22050
static unsigned tone_hz, tone_left, phase;
static void sfx(unsigned hz, unsigned ms) { tone_hz = hz, tone_left = RATE * ms / 1000, phase = 0; }
static void sound(void) {
    static short buf[2 * 256];
    unsigned n = fk_audio_free();
    if (n > 256) n = 256;
    for (unsigned i = 0; i < n; i++) {
        short v = 0;
        if (tone_left) v = (phase++ / (RATE / 2 / tone_hz)) & 1 ? 2500 : -2500, tone_left--;
        buf[2 * i] = buf[2 * i + 1] = v;
    }
    if (n) fk_audio_write(buf, n);
}

static int on_snake(int x, int y) {
    for (int i = 0; i < len; i++)
        if (sx[i] == x && sy[i] == y) return 1;
    return 0;
}

static void apple(void) {
    do ax = 1 + rand() % (W - 2), ay = 2 + rand() % (H - 3);
    while (on_snake(ax, ay));
    fk_text_put(ax, ay, 0x25CF, FK_ATTR(FK_LIGHTRED, FK_GREEN));   /* ● */
}

static void status(void) {
    char t[64];
    snprintf(t, sizeof t, " SNAKE   score %d   best %d   length %d ", score, best, len);
    fk_text_fill(0, 0, W, 1, ' ', FK_ATTR(FK_BLACK, FK_CYAN));
    fk_text_puts(1, 0, t, FK_ATTR(FK_BLACK, FK_CYAN));
}

static int play(void) {
    W = fk_text_cols(), H = fk_text_rows();
    fk_text_clear(FK_ATTR(FK_BLACK, FK_GREEN));
    for (int x = 0; x < W; x++) fk_text_put(x, 1, 0x2580, FK_ATTR(FK_BROWN, FK_GREEN)), fk_text_put(x, H - 1, 0x2584, FK_ATTR(FK_BROWN, FK_GREEN));
    for (int y = 1; y < H; y++) fk_text_put(0, y, 0x2588, FK_ATTR(FK_BROWN, FK_GREEN)), fk_text_put(W - 1, y, 0x2588, FK_ATTR(FK_BROWN, FK_GREEN));
    len = 5, dir = 0, score = 0;
    for (int i = 0; i < len; i++) sx[i] = W / 2 - i, sy[i] = H / 2;
    for (int i = 0; i < len; i++) fk_text_put(sx[i], sy[i], ' ', FK_ATTR(FK_BLACK, FK_YELLOW));
    apple();
    status();
    unsigned long long t = fk_time_us();
    int grow = 0;
    for (;;) {
        fk_key_t k;
        int nd = dir;
        while (fk_key_get(&k)) {
            if (k.code == FK_KEY_ESC) return -1;
            if (k.code == FK_KEY_RIGHT) nd = 0;
            if (k.code == FK_KEY_DOWN) nd = 1;
            if (k.code == FK_KEY_LEFT) nd = 2;
            if (k.code == FK_KEY_UP) nd = 3;
        }
        if ((nd + 2) % 4 != dir) dir = nd;             /* no turning back on yourself */
        sound();
        const unsigned long long step = 120000 - (len > 60 ? 60 : len) * 1000;
        if (fk_time_us() - t < step) { fk_sleep_ms(2); continue; }
        t = fk_time_us();
        const int nx = sx[0] + dx[dir], ny = sy[0] + dy[dir];
        if (nx <= 0 || nx >= W - 1 || ny <= 1 || ny >= H - 1 || on_snake(nx, ny)) return score;
        if (!grow) fk_text_put(sx[len - 1], sy[len - 1], ' ', FK_ATTR(FK_BLACK, FK_GREEN));
        else if (len < MAXLEN) len++, grow--;
        memmove(sx + 1, sx, sizeof sx[0] * (size_t)(len - 1));
        memmove(sy + 1, sy, sizeof sy[0] * (size_t)(len - 1));
        sx[0] = nx, sy[0] = ny;
        fk_text_put(sx[1], sy[1], ' ', FK_ATTR(FK_BLACK, FK_YELLOW));
        fk_text_put(nx, ny, 0x263B, FK_ATTR(FK_BLACK, FK_YELLOW));   /* ☻ the head */
        if (nx == ax && ny == ay) {
            score += 10, grow += 4;
            if (score > best) best = score;
            sfx(1320, 40);
            apple();
            status();
        }
    }
}

int main(void) {
    srand((unsigned)fk_time_us());
    fk_text_cursor(0);
    fk_audio_open(RATE);
    for (;;) {
        const int r = play();
        if (r < 0) break;
        sfx(150, 500);
        fk_text_puts(W / 2 - 13, H / 2, "  GAME OVER: Enter, Esc  ", FK_ATTR(FK_YELLOW, FK_RED));
        fk_key_t k;
        do {
            sound();
            if (!fk_key_get(&k)) fk_sleep_ms(10), k.code = 0;
        } while (k.code != FK_KEY_ENTER && k.code != FK_KEY_ESC);
        if (k.code == FK_KEY_ESC) break;
    }
    fk_text_clear(FK_ATTR(FK_GREY, FK_BLACK));
    return 0;
}
