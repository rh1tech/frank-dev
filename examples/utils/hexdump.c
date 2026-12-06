/* hexdump.c: a file in hex and text, a screen at a time. run hexdump.c FILE
 * Space or PgDn: the next screen, Up/Down: a line, Esc: the end. */
#include <fk.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc < 2) return printf("hexdump FILE\n"), 1;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return printf("%s: cannot open it\n", argv[1]), 1;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    const int rows = fk_text_rows() - 2, cols = fk_text_cols();
    const int per = cols >= 100 ? 24 : 16;
    long top = 0;
    fk_text_cursor(0);
    for (;;) {
        fk_text_clear(FK_ATTR(FK_LIGHTCYAN, FK_BLUE));
        char t[120];
        snprintf(t, sizeof t, " %s: %ld bytes, at %08lX ", argv[1], size, top);
        fk_text_fill(0, 0, cols, 1, ' ', FK_ATTR(FK_BLACK, FK_CYAN));
        fk_text_puts(1, 0, t, FK_ATTR(FK_BLACK, FK_CYAN));
        fseek(f, top, SEEK_SET);
        for (int r = 0; r < rows; r++) {
            unsigned char b[24];
            const int n = (int)fread(b, 1, (size_t)per, f);
            if (n <= 0) break;
            snprintf(t, sizeof t, "%08lX", top + (long)r * per);
            fk_text_puts(0, r + 1, t, FK_ATTR(FK_YELLOW, FK_BLUE));
            for (int i = 0; i < n; i++) {
                snprintf(t, sizeof t, "%02X", b[i]);
                fk_text_puts(10 + i * 3 + (i >= per / 2), r + 1, t, b[i] ? FK_ATTR(FK_WHITE, FK_BLUE) : FK_ATTR(FK_LIGHTBLUE, FK_BLUE));
                fk_text_put(12 + per * 3 + i, r + 1, b[i] >= 32 && b[i] < 127 ? b[i] : 0x00B7, FK_ATTR(FK_LIGHTGREEN, FK_BLUE));
            }
        }
        fk_text_fill(0, rows + 1, cols, 1, ' ', FK_ATTR(FK_BLACK, FK_CYAN));
        fk_text_puts(1, rows + 1, "Space/PgDn next  PgUp back  Up/Down a line  Home/End  Esc ends", FK_ATTR(FK_BLACK, FK_CYAN));
        fk_key_t k;
        fk_key_wait(&k);
        const long page = (long)rows * per, last = size > page ? (size - page + per - 1) / per * per : 0;
        if (k.code == FK_KEY_ESC) break;
        if (k.code == ' ' || k.code == FK_KEY_PGDN) top += page;
        if (k.code == FK_KEY_PGUP) top -= page;
        if (k.code == FK_KEY_DOWN) top += per;
        if (k.code == FK_KEY_UP) top -= per;
        if (k.code == FK_KEY_HOME) top = 0;
        if (k.code == FK_KEY_END) top = last;
        if (top > last) top = last;
        if (top < 0) top = 0;
    }
    fclose(f);
    fk_text_clear(FK_ATTR(FK_GREY, FK_BLACK));
    return 0;
}
