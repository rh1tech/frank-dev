/* tape.c: the tape input. Every second: the level, the edges that came, and
 * the tone they make (from the pulses' lengths: two pulses a cycle). Play a
 * tape, or a tone, into the TAPE socket. A key ends it ("auto": 3 seconds). */
#include <fk.h>
#include <stdio.h>
#include <string.h>

static unsigned p[1024];

int main(int argc, char **argv) {
    const int autorun = argc > 1 && !strcmp(argv[1], "auto");
    if (fk_tape_open()) {
        printf("no tape input\n");
        return 1;
    }
    printf("tape: the level, edges a second, the tone\n");
    for (int sec = 0;; sec++) {
        unsigned long long t0 = fk_time_us(), sum = 0;
        unsigned edges = 0, shortest = 0xFFFFFFFF, longest = 0;
        while (fk_time_us() - t0 < 1000000) {
            const int n = fk_tape_read(p, 1024);
            for (int i = 0; i < n; i++) {
                const unsigned us = p[i] & 0x7FFFFFFF;
                if (us > 100000) continue;              /* a pause, not part of a tone */
                edges++, sum += us;
                if (us < shortest) shortest = us;
                if (us > longest) longest = us;
            }
            fk_key_t k;
            if (!autorun && fk_key_get(&k)) goto out;
        }
        if (edges)
            printf("level %d: %5u edges, %5u Hz (pulses %u..%u us)\n", fk_tape_level(), edges,
                   (unsigned)(500000ull * edges / sum), shortest, longest);
        else
            printf("level %d: nothing\n", fk_tape_level());
        if (autorun && sec >= 2) break;
    }
out:
    if (fk_tape_lost()) printf("%u pulses lost\n", fk_tape_lost());
    fk_tape_close();
    return 0;
}
