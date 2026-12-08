/* music.c: a sound file in the background and effects over it (PicoMite V8's
 * PLAY MP3 and PLAY MODSAMPLE).
 *   run music.c SONG [EFFECT.wav]
 * SONG: MP3, FLAC, WAV or MOD. Space pauses, the arrows seek, 1..4 play the
 * effect at four speeds and pans, L loops it (L again stops), Esc ends. */
#include <fk.h>
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc < 2) return printf("run music.c SONG [EFFECT.wav]\n"), 1;
    if (fk_music_play(argv[1])) return printf("%s: cannot be played\n", argv[1]), 1;
    const int fx = argc > 2 ? fk_sound_load(argv[2]) : -1;
    int paused = 0, loop = -1;
    fk_text_clear(0x07);
    for (;;) {
        fk_music_t m;
        const int st = fk_music_info(&m);
        if (st == 3 || st == 0) break;
        char line[80];
        snprintf(line, sizeof line, "%s  %u:%02u / %u:%02u   ", st == 2 ? "paused " : "playing", m.pos_ms / 60000,
                 m.pos_ms / 1000 % 60, m.len_ms / 60000, m.len_ms / 1000 % 60);
        fk_text_puts(2, 2, line, 0x0F);
        fk_text_puts(2, 4, "Space pause  <- -> seek  1-4 effect  L loop  Esc", 0x07);
        fk_key_t k;
        if (!fk_key_get(&k)) {
            fk_sleep_ms(50);
            continue;
        }
        if (k.code == FK_KEY_ESC) break;
        if (k.code == ' ') fk_music_pause(paused ^= 1);
        if (k.code == FK_KEY_LEFT) fk_music_seek(-10);
        if (k.code == FK_KEY_RIGHT) fk_music_seek(10);
        if (fx >= 0 && k.code >= '1' && k.code <= '4') {
            const int n = (int)k.code - '1';
            fk_sound_play(fx, 100, -90 + n * 60, 700 + n * 300, 0);      /* left to right, higher and higher */
        }
        if (fx >= 0 && (k.code == 'l' || k.code == 'L')) {
            if (loop >= 0) fk_sound_stop(loop), loop = -1;              /* faded out over 5 ms */
            else loop = fk_sound_play(fx, 60, 0, 1000, 1);
        }
    }
    fk_music_stop();
    return 0;
}
