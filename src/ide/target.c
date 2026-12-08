/*
 * frank-dev — Make firmware's choice of the board it is for (see target.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A board and a video output pick a player (uf2.c: this board's, built in,
 * or a pair of them on the card); the clocks are the board's own unless
 * changed: the CPU at 252, 378 or 504 MHz (the video's TMDS and VGA clocks
 * divide all three), the PSRAM and the flash at most as fast as the board
 * takes them.
 */
#include "target.h"

#include <stdio.h>
#include <string.h>

#include "kbd/kbd.h"
#include "sys/settings.h"
#include "sys/sys.h"
#include "term/term.h"
#include "ui/ui.h"
#include "video/vid.h"

#define MAXB 24
static uf2_board_t all[MAXB];
static int nall;

/* the boards, each once, in the list's order */
static int boards_of(int *first, int max) {
    int n = 0;
    for (int i = 0; i < nall && n < max; i++) {
        bool seen = false;
        for (int k = 0; k < n && !seen; k++) seen = !strcmp(all[first[k]].board, all[i].board);
        if (!seen) first[n++] = i;
    }
    return n;
}
/* the outputs a board has: the entries of all[] for it */
static int outputs_of(const char *board, int *out, int max) {
    int n = 0;
    for (int i = 0; i < nall && n < max; i++)
        if (!strcmp(all[i].board, board)) out[n++] = i;
    return n;
}

static const unsigned cpus[] = {252, 378, 504};
#define NCPU 3
/* the PSRAM's and the flash's steps, up to the board's best */
static int psram_steps(const uf2_board_t *b, unsigned *s) {
    static const unsigned all_[] = {66, 84, 100, 133, 168};
    int n = 0;
    for (int i = 0; i < 5; i++)
        if (all_[i] <= b->psram_mhz) s[n++] = all_[i];
    if (!n || s[n - 1] != b->psram_mhz) s[n++] = b->psram_mhz;
    return n;
}
static int flash_steps(const uf2_board_t *b, unsigned *s) {
    static const unsigned all_[] = {33, 50, 66, 84, 100, 126};
    int n = 0;
    for (int i = 0; i < 6; i++)
        if (all_[i] <= b->flash_mhz) s[n++] = all_[i];
    if (!n || s[n - 1] != b->flash_mhz) s[n++] = b->flash_mhz;
    return n;
}
static int index_of(const unsigned *s, int n, unsigned v) {
    for (int i = 0; i < n; i++)
        if (s[i] == v) return i;
    return -1;
}

bool target_dialog(uf2_target_t *t, uf2_board_t *chosen) {
    nall = uf2_boards(all, MAXB);
    int bl[MAXB], ol[MAXB];
    const int nb = boards_of(bl, MAXB);
    /* where the last choice was */
    int cur = 0;
    for (int i = 0; i < nall; i++)
        if (!strcmp(i ? all[i].id : "", cfg.uf2_target)) cur = i;
    unsigned ps[8], fl[8];
    int cpu_i, ps_i, fl_i, nps, nfl;
#define RESET_CLOCKS(useCfg)                                                                     \
    do {                                                                                         \
        const uf2_board_t *b_ = &all[cur];                                                       \
        nps = psram_steps(b_, ps), nfl = flash_steps(b_, fl);                                    \
        cpu_i = index_of(cpus, NCPU, (useCfg) && cfg.uf2_cpu ? (unsigned)cfg.uf2_cpu : b_->cpu_mhz); \
        ps_i = index_of(ps, nps, (useCfg) && cfg.uf2_psram ? (unsigned)cfg.uf2_psram : b_->psram_mhz); \
        fl_i = index_of(fl, nfl, (useCfg) && cfg.uf2_flash ? (unsigned)cfg.uf2_flash : b_->flash_mhz); \
        if (cpu_i < 0) cpu_i = index_of(cpus, NCPU, b_->cpu_mhz);                                \
        if (cpu_i < 0) cpu_i = NCPU - 1;                                                         \
        if (ps_i < 0) ps_i = nps - 1;                                                            \
        if (fl_i < 0) fl_i = nfl - 1;                                                            \
    } while (0)
    RESET_CLOCKS(true);

    const int W = 62, H = 15;
    ui_win_t win;
    ui_win_center(&win, W, H, UI_DIALOG.frame, "Make firmware: for which board", true);
    vid_cursor(0, 0, false);
    int row = 0;
    static const char *const labels[] = {"Board", "Output", "CPU", "PSRAM", "Flash"};
    for (;;) {
        const uf2_board_t *b = &all[cur];
        const int no = outputs_of(b->board, ol, MAXB);
        char v[5][64];
        snprintf(v[0], sizeof v[0], "%s%s", b->board, cur == 0 ? " (this board)" : "");
        snprintf(v[1], sizeof v[1], "%s", b->video_name);
        snprintf(v[2], sizeof v[2], "%u MHz%s", cpus[cpu_i], cpus[cpu_i] == b->cpu_mhz ? "  (its own)" : "");
        snprintf(v[3], sizeof v[3], "%u MHz%s", ps[ps_i], ps[ps_i] == b->psram_mhz ? "  (its best)" : "");
        snprintf(v[4], sizeof v[4], "%u MHz%s", fl[fl_i], fl[fl_i] == b->flash_mhz ? "  (its best)" : "");
        const int counts[5] = {nb, no, NCPU, nps, nfl};
        for (int r = 0; r < 5; r++) {
            const int y = win.y + 2 + r;
            const uint8_t a = r == row ? UI_DIALOG.sel : UI_DIALOG.text;
            scr_fill(win.x + 2, y, W - 4, 1, ' ', UI_DIALOG.text);
            scr_puts(win.x + 3, y, labels[r], UI_DIALOG.text);
            scr_fill(win.x + 12, y, W - 15, 1, ' ', a);
            char line[80];
            snprintf(line, sizeof line, counts[r] > 1 ? "\xE2\x97\x84 %s \xE2\x96\xBA" : "  %s", v[r]);
            scr_putsn(win.x + 13, y, line, W - 17, a, false);
        }
        /* what it is */
        scr_fill(win.x + 2, win.y + 8, W - 4, 3, ' ', UI_DIALOG.text);
        scr_putsn(win.x + 3, win.y + 8, b->name, W - 6, UI_DIALOG.text, false);
        char info[96];
        snprintf(info, sizeof info, "%u MB of flash for it%s", (b->flash_kb + 1023) / 1024,
                 cur == 0 ? ", launched from here" : ", written to that board");
        scr_putsn(win.x + 3, win.y + 9, info, W - 6, UI_DIALOG.text, false);
        if (nall == 1) scr_putsn(win.x + 3, win.y + 10, "No other boards' players in /frankdev/players.", W - 6, UI_DIALOG.hot, false);
        scr_putsn(win.x + 3, win.y + 12, "Up, Down: a row  Left, Right: change  Enter: make  Esc", W - 6, UI_DIALOG.hot, false);

        kbd_key_t k;
        sys_key(&k, -1);
        if (k.code == KEY_ESC) {
            ui_win_close(&win);
            return false;
        }
        if (k.code == KEY_ENTER) break;
        if (k.code == KEY_UP) row = (row + 4) % 5;
        else if (k.code == KEY_DOWN || k.code == KEY_TAB) row = (row + 1) % 5;
        else if (k.code == KEY_LEFT || k.code == KEY_RIGHT) {
            const int d = k.code == KEY_LEFT ? -1 : 1;
            if (row == 0 && nb > 1) {   /* another board: its first output, its own clocks */
                int bi = 0;
                for (int i = 0; i < nb; i++)
                    if (!strcmp(all[bl[i]].board, b->board)) bi = i;
                cur = bl[(bi + nb + d) % nb];
                RESET_CLOCKS(false);
            } else if (row == 1 && no > 1) {
                int oi = 0;
                for (int i = 0; i < no; i++)
                    if (ol[i] == cur) oi = i;
                cur = ol[(oi + no + d) % no];
            } else if (row == 2) cpu_i = (cpu_i + NCPU + d) % NCPU;
            else if (row == 3) ps_i = (ps_i + nps + d) % nps;
            else if (row == 4) fl_i = (fl_i + nfl + d) % nfl;
        }
    }
    ui_win_close(&win);
    const uf2_board_t *b = &all[cur];
    memset(t, 0, sizeof *t);
    snprintf(t->id, sizeof t->id, "%s", cur ? b->id : "");
    t->cpu_mhz = cpus[cpu_i], t->psram_mhz = ps[ps_i], t->flash_mhz = fl[fl_i];
    if (chosen) *chosen = *b;
    /* remembered: the board, and the clocks that are not its own */
    snprintf(cfg.uf2_target, sizeof cfg.uf2_target, "%s", t->id);
    cfg.uf2_cpu = t->cpu_mhz == b->cpu_mhz ? 0 : (int)t->cpu_mhz;
    cfg.uf2_psram = t->psram_mhz == b->psram_mhz ? 0 : (int)t->psram_mhz;
    cfg.uf2_flash = t->flash_mhz == b->flash_mhz ? 0 : (int)t->flash_mhz;
    config_save();
    return true;
#undef RESET_CLOCKS
}
