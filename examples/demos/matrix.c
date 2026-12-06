/* matrix.c: the digital rain, in green Latin, Greek and Cyrillic. A key ends it. */
#include <fk.h>
#include <stdlib.h>

static const unsigned glyphs[] = {
    'A', 'Z', '7', '3', 0x03A3, 0x03A8, 0x03A9, 0x03BB, 0x03BE, 0x0416, 0x0414, 0x042F, 0x0429, 0x0436,
    0x0444, 0x044E, '#', '$', '%', '&', '<', '>', 0x00A5, 0x00A7, 0x00B6, 0x2261, 0x221E, 0x2248};
#define NG ((int)(sizeof glyphs / sizeof glyphs[0]))

int main(void) {
    const int W = fk_text_cols(), H = fk_text_rows();
    int *head = malloc(sizeof(int) * (size_t)W), *speed = malloc(sizeof(int) * (size_t)W), *len = malloc(sizeof(int) * (size_t)W);
    if (!head || !speed || !len) return 1;
    fk_text_cursor(0);
    fk_text_clear(FK_ATTR(FK_GREEN, FK_BLACK));
    srand((unsigned)fk_time_us());
    for (int x = 0; x < W; x++) head[x] = -(rand() % H), speed[x] = 1 + rand() % 3, len[x] = 6 + rand() % 18;
    unsigned tick = 0;
    fk_key_t k;
    while (!fk_key_get(&k)) {
        for (int x = 0; x < W; x++) {
            if (tick % (unsigned)speed[x]) continue;
            const int y = head[x];
            if (y >= 0 && y < H) fk_text_put(x, y, glyphs[rand() % NG], FK_ATTR(FK_WHITE, FK_BLACK));
            if (y - 1 >= 0 && y - 1 < H) fk_text_put(x, y - 1, glyphs[rand() % NG], FK_ATTR(FK_LIGHTGREEN, FK_BLACK));
            if (y - 3 >= 0 && y - 3 < H) fk_text_put(x, y - 3, glyphs[rand() % NG], FK_ATTR(FK_GREEN, FK_BLACK));
            if (y - len[x] >= 0 && y - len[x] < H) fk_text_put(x, y - len[x], ' ', FK_ATTR(FK_GREEN, FK_BLACK));
            if (++head[x] - len[x] > H) head[x] = -(rand() % 10), speed[x] = 1 + rand() % 3, len[x] = 6 + rand() % 18;
        }
        tick++;
        fk_sleep_ms(30);
    }
    fk_text_clear(FK_ATTR(FK_GREY, FK_BLACK));
    return 0;
}
