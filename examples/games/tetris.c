/* tetris.c: falling blocks in the text mode, with sound.
 * Left/Right move, Up rotates, Down drops faster, Space drops, P pauses, Esc ends. */
#include <fk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BW 10
#define BH 20

/* the seven pieces as 4x4 bit masks, one rotation; the rest are turned at run time */
static const unsigned short shapes[7] = {0x0F00, 0x4460, 0x2260, 0x0660, 0x0C60, 0x06C0, 0x0E40};
static const int colours[7] = {FK_LIGHTCYAN, FK_BROWN, FK_LIGHTBLUE, FK_YELLOW, FK_LIGHTRED, FK_LIGHTGREEN, FK_PINK};

static int board[BH][BW];   /* 0 empty, else the colour + 1 */
static int ox, oy;          /* where the board is drawn */
static int score, lines, level;

/* ---- sound: a square wave fed to the stream as there is room, so it never waits ---- */
#define RATE 22050
static unsigned tone_hz, tone_left, phase;
static void sfx(unsigned hz, unsigned ms) { tone_hz = hz, tone_left = RATE * ms / 1000, phase = 0; }
static void sound(void) {
    static short buf[2 * 256];
    unsigned n = fk_audio_free();
    if (n > 256) n = 256;
    for (unsigned i = 0; i < n; i++) {
        short v = 0;
        if (tone_left) {
            v = (phase++ / (RATE / 2 / tone_hz)) & 1 ? 2500 : -2500;
            tone_left--;
        }
        buf[2 * i] = buf[2 * i + 1] = v;
    }
    if (n) fk_audio_write(buf, n);
}

static unsigned short rotate(unsigned short s) {
    unsigned short r = 0;
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++)
            if (s & (0x8000 >> (y * 4 + x))) r |= 0x8000 >> (x * 4 + (3 - y));
    return r;
}

static int fits(unsigned short s, int px, int py) {
    for (int i = 0; i < 16; i++) {
        if (!(s & (0x8000 >> i))) continue;
        const int x = px + i % 4, y = py + i / 4;
        if (x < 0 || x >= BW || y >= BH) return 0;
        if (y >= 0 && board[y][x]) return 0;
    }
    return 1;
}

static void cell(int x, int y, int colour) {
    const int a = colour ? FK_ATTR(FK_BLACK, colour) : FK_ATTR(FK_DARKGREY, FK_BLACK);
    fk_text_put(ox + 2 * x, oy + y, colour ? ' ' : 0x00B7, a);
    fk_text_put(ox + 2 * x + 1, oy + y, ' ', a);
}

static void draw_piece(unsigned short s, int px, int py, int colour) {
    for (int i = 0; i < 16; i++)
        if ((s & (0x8000 >> i)) && py + i / 4 >= 0) cell(px + i % 4, py + i / 4, colour);
}

static void draw_board(void) {
    for (int y = 0; y < BH; y++)
        for (int x = 0; x < BW; x++) cell(x, y, board[y][x] ? board[y][x] - 1 : 0);
}

static void draw_side(int next) {
    char t[40];
    const int sx = ox + 2 * BW + 4, a = FK_ATTR(FK_WHITE, FK_BLUE);
    snprintf(t, sizeof t, "Score  %6d", score), fk_text_puts(sx, oy + 1, t, a);
    snprintf(t, sizeof t, "Lines  %6d", lines), fk_text_puts(sx, oy + 2, t, a);
    snprintf(t, sizeof t, "Level  %6d", level), fk_text_puts(sx, oy + 3, t, a);
    fk_text_puts(sx, oy + 5, "Next", a);
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++) {
            const int on = shapes[next] & (0x8000 >> (y * 4 + x));
            const int c = on ? FK_ATTR(FK_BLACK, colours[next]) : a;
            fk_text_put(sx + 2 * x, oy + 7 + y, ' ', c), fk_text_put(sx + 2 * x + 1, oy + 7 + y, ' ', c);
        }
    fk_text_puts(sx, oy + 13, "↑ rotate   ← → move", a);
    fk_text_puts(sx, oy + 14, "↓ down    Space drop", a);
    fk_text_puts(sx, oy + 15, "P pause    Esc end", a);
}

/* full rows go, the rest falls; how many went */
static int clear_rows(void) {
    int n = 0;
    for (int y = BH - 1; y >= 0; y--) {
        int full = 1;
        for (int x = 0; x < BW; x++) full &= board[y][x] != 0;
        if (!full) continue;
        memmove(&board[1], &board[0], sizeof board[0] * (size_t)y);
        memset(board[0], 0, sizeof board[0]);
        n++, y++;
    }
    return n;
}

static int play(void) {
    memset(board, 0, sizeof board);
    score = lines = 0, level = 1;
    fk_text_clear(FK_ATTR(FK_WHITE, FK_BLUE));
    ox = (fk_text_cols() - 2 * BW - 26) / 2, oy = (fk_text_rows() - BH) / 2;
    for (int y = -1; y <= BH; y++)       /* the well */
        for (int x = -1; x <= 2 * BW; x++)
            if (y < 0 || y == BH || x < 0 || x == 2 * BW) fk_text_put(ox + x, oy + y, ' ', FK_ATTR(FK_BLACK, FK_GREY));
    fk_text_puts(ox + BW - 3, oy - 1, "TETRIS", FK_ATTR(FK_BLUE, FK_GREY));
    int cur = rand() % 7, next = rand() % 7;
    unsigned short s = shapes[cur];
    int px = 3, py = -2, paused = 0;
    unsigned long long fall = fk_time_us();
    draw_board();
    draw_side(next);
    for (;;) {
        sound();
        fk_key_t k;
        int moved = 0;
        while (fk_key_get(&k)) {
            if (k.code == FK_KEY_ESC) return -1;
            if (k.code == 'p' || k.code == 'P') {
                paused = !paused;
                fk_text_puts(ox + BW - 3, oy + BH / 2, paused ? "PAUSED" : "      ", FK_ATTR(FK_YELLOW, FK_RED));
                if (!paused) draw_board();
            }
            if (paused) continue;
            draw_piece(s, px, py, 0);
            if (k.code == FK_KEY_LEFT && fits(s, px - 1, py)) px--, moved = 1;
            if (k.code == FK_KEY_RIGHT && fits(s, px + 1, py)) px++, moved = 1;
            if (k.code == FK_KEY_UP) {
                const unsigned short r = rotate(s);
                for (int kick = 0; kick < 3; kick++) {          /* against a wall: a step aside */
                    const int dx = kick == 0 ? 0 : kick == 1 ? -1 : 1;
                    if (fits(r, px + dx, py)) { s = r, px += dx, moved = 1, sfx(660, 15); break; }
                }
            }
            if (k.code == FK_KEY_DOWN && fits(s, px, py + 1)) py++, score++, fall = fk_time_us();
            if (k.code == ' ') {
                while (fits(s, px, py + 1)) py++, score += 2;
                fall = 0;
            }
            draw_piece(s, px, py, colours[cur]);
        }
        (void)moved;
        if (paused) { fk_sleep_ms(10); continue; }
        const unsigned long long step = 800000ull - (unsigned long long)(level - 1) * 70000ull;
        if (fk_time_us() - fall < (step > 80000 ? step : 80000)) { fk_sleep_ms(5); continue; }
        fall = fk_time_us();
        draw_piece(s, px, py, 0);
        if (fits(s, px, py + 1)) {
            py++;
            draw_piece(s, px, py, colours[cur]);
            continue;
        }
        /* it lands */
        for (int i = 0; i < 16; i++)
            if ((s & (0x8000 >> i))) {
                if (py + i / 4 < 0) return score;                 /* over the top: the end */
                board[py + i / 4][px + i % 4] = colours[cur] + 1;
            }
        const int n = clear_rows();
        static const int points[5] = {0, 100, 300, 500, 800};
        score += points[n] * level, lines += n;
        level = 1 + lines / 10;
        sfx(n ? 880 + 220 * n : 220, n ? 120 : 30);
        draw_board();
        cur = next, next = rand() % 7, s = shapes[cur], px = 3, py = -2;
        draw_side(next);
        if (!fits(s, px, py)) return score;
    }
}

int main(void) {
    srand((unsigned)fk_time_us());
    fk_text_cursor(0);
    fk_audio_open(RATE);
    int best = 0;
    for (;;) {
        const int r = play();
        if (r < 0) break;
        if (r > best) best = r;
        sfx(110, 400);
        char t[64];
        snprintf(t, sizeof t, " GAME OVER: %d (best %d) ", r, best);
        fk_text_puts((fk_text_cols() - (int)strlen(t)) / 2, oy + BH / 2 - 1, t, FK_ATTR(FK_YELLOW, FK_RED));
        fk_text_puts((fk_text_cols() - 30) / 2, oy + BH / 2 + 1, " Enter: again    Esc: end ", FK_ATTR(FK_WHITE, FK_RED));
        fk_key_t k;
        do {
            sound();
            if (!fk_key_get(&k)) { fk_sleep_ms(10); k.code = 0; }
        } while (k.code != FK_KEY_ENTER && k.code != FK_KEY_ESC);
        if (k.code == FK_KEY_ESC) break;
    }
    fk_text_clear(FK_ATTR(FK_GREY, FK_BLACK));
    return 0;
}
