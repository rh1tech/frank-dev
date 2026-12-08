/* threads.c: three counters running at once (PicoMite V8's THREAD START):
 * each thread draws its own line and sleeps at its own pace; main waits for
 * a key. Threads take turns where a program waits (fk_sleep_ms here). */
#include <fk.h>
#include <stdio.h>

static void counter(void *arg) {
    const int row = (int)(long)arg;
    char s[40];
    for (int i = 0;; i++) {
        snprintf(s, sizeof s, "thread %d: %6d", fk_thread_self(), i);
        fk_text_puts(4, row, s, (unsigned char)(0x09 + row));
        fk_sleep_ms(row * 40);                  /* a different pace each */
    }
}

int main(void) {
    fk_text_clear(0x07);
    for (int r = 2; r <= 4; r++) fk_thread_start(counter, (void *)(long)r, 4096);
    fk_text_puts(4, 7, "a key ends it", 0x07);
    fk_key_t k;
    fk_key_wait(&k);                            /* (the threads run while main waits here) */
    return 0;                                   /* the threads end with the program */
}
