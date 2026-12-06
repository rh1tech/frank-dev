/* fkdemo.c: the text screen and the keys through <fk.h>. Esc ends it. */
#include <fk.h>
#include <stdio.h>

int main(void)
{
    int w = fk_text_cols(), h = fk_text_rows();
    fk_text_clear(FK_ATTR(FK_WHITE, FK_BLUE));
    fk_text_fill(0, 0, w, 1, ' ', FK_ATTR(FK_BLACK, FK_CYAN));
    fk_text_puts(2, 0, "fkdemo: arrows move the face, Esc ends", FK_ATTR(FK_BLACK, FK_CYAN));
    for (int i = 0; i < 16; i++)
        fk_text_fill(2 + i * 4, 2, 3, 1, ' ', FK_ATTR(0, i));
    int x = w / 2, y = h / 2, frames = 0;
    fk_text_cursor(0);
    for (;;) {
        fk_text_put(x, y, 0x263A, FK_ATTR(FK_YELLOW, FK_BLUE));   /* ☺ */
        fk_key_t k;
        if (fk_key_get(&k)) {
            fk_text_put(x, y, ' ', FK_ATTR(FK_WHITE, FK_BLUE));
            if (k.code == FK_KEY_ESC) break;
            if (k.code == FK_KEY_LEFT && x > 0) x--;
            if (k.code == FK_KEY_RIGHT && x < w - 1) x++;
            if (k.code == FK_KEY_UP && y > 1) y--;
            if (k.code == FK_KEY_DOWN && y < h - 2) y++;
        }
        char s[48];
        snprintf(s, sizeof s, " %d x %d   frame %d ", x, y, frames++);
        fk_text_puts(2, h - 1, s, FK_ATTR(FK_BLACK, FK_CYAN));
        fk_sleep_ms(20);
    }
    fk_text_cursor(1);
    fk_text_clear(FK_ATTR(FK_GREY, FK_BLACK));
    printf("fkdemo: %d frames\n", frames);
    return 0;
}
