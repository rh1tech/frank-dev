/*
 * frank-dev — the welcome (see welcome.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Screen one, the self test: the FRANK wordmark at the top left (FRANK Next
 * 2's silkscreen, src/video/logo.h, drawn in cells of its own), the versions, the board, then the parts as they come up, the
 * memory counted up, "Press Win+F12 to run Setup", and the firmware's ID
 * string at the bottom. Screen two, the system configuration: a
 * double-framed table in two columns, the way the 1989 AMI BIOS showed it
 * before booting DOS. White and grey on black.
 */
#include "welcome.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico.h"
#include "pico/stdlib.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/input.h"
#include "frank/launch.h"
#include "frank/storage.h"
#ifndef FRANK_HOST
#include "hardware/structs/watchdog.h"
#endif
#include "api/audio.h"
#include "fs/fsx.h"
#include "kbd/kbd.h"
#include "net/net.h"
#include "player/player.h"
#include "sys/clock.h"
#include "sys/settings.h"
#include "term/term.h"
#include "ui/ui.h"
#include "util/text.h"
#include "video/vid.h"

#define A_TEXT  0x07
#define A_BRITE 0x0F
#define A_RED   0x0C
#define A_BADGE 0x4F        /* white on red */

static int y;               /* the next self-test line */
static bool on, skipped;

/* ---- the logo: its tiles into the user glyphs, then into cells ---- */

#include "video/logo.h"

static void logo(int x, int y0, uint8_t attr) {
    uint32_t *cells = vid_cells();
    const int cols = vid_cols();
    for (int r = 0; r < LOGO_ROWS; r++)
        for (int c = 0; c < LOGO_COLS; c++) {
            const int i = r * LOGO_COLS + c;
            vid_set_user_glyph(i, &logo_tiles[i * 16]);
            cells[(y0 + r) * cols + x + c] = VID_CELL(vid_user_glyph(i), attr);
        }
}

/* ---- facts ---- */

static const char *chip_name(void) {
#if defined(PICO_RP2350A) && PICO_RP2350A
    return "RP2350A";
#else
    return "RP2350B";
#endif
}

static unsigned flash_kb(void) {
#ifdef PICO_FLASH_SIZE_BYTES
    return PICO_FLASH_SIZE_BYTES / 1024;
#else
    return 16384;
#endif
}

/* what is plugged in, as far as the input driver knows (frank/input.h) */
static const char *keyboard_name(void) {
    switch (frank_input_keyboard()) {
        case FRANK_KBD_USB: return "USB";
        case FRANK_KBD_PS2: return "PS/2";
        default: return "None";
    }
}

static const char *console_name(void) { return FRANK_CONSOLE_USB ? "USB CDC" : "UART0"; }

/* the card: its file system and size */
static void card_info(char *out, int cap) {
    DWORD fre;
    FATFS *f;
    if (f_getfree("", &fre, &f) != FR_OK) {
        snprintf(out, (size_t)cap, "None");
        return;
    }
    const unsigned long mb = (unsigned long)((unsigned long long)(f->n_fatent - 2) * f->csize * 512 >> 20);
    snprintf(out, (size_t)cap, "%s %lu MB", f->fs_type == FS_EXFAT ? "exFAT" : f->fs_type == FS_FAT32 ? "FAT32" : "FAT", mb);
}

/* "Dec  7 2026" -> "12/07/26", the ROM-BIOS date's form */
static void bios_date(char *out, int cap) {
    static const char m[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *d = __DATE__;
    int mon = 1;
    for (int i = 0; i < 12; i++)
        if (!strncmp(d, m + 3 * i, 3)) mon = i + 1;
    snprintf(out, (size_t)cap, "%02d/%02d/%c%c", mon, (d[4] == ' ' ? 0 : d[4] - '0') * 10 + d[5] - '0', d[9], d[10]);
}

/* ---- waiting ---- */

/* ms of the screen, or until a key; the console and the watchdog served.
 * Win+F12 runs Setup (kbd_get does) and comes back here. */
static bool screen_wait(int ms) {
    const uint32_t t0 = time_us_32();
    while (time_us_32() - t0 < (uint32_t)ms * 1000u) {
        vid_present();
        frank_watchdog_feed();
        frank_crumb_tick();             /* the stall watcher sees a live loop */
        frank_console_poll(NULL, NULL);
        kbd_poll();
        kbd_key_t k;
        if (kbd_get(&k)) return true;
        busy_wait_us_32(2000);
    }
    return false;
}

/* ---- screen one ---- */

/* the player (src/player) left for frank-dev's commander: no countdown this
 * time, the firmware still starts at the next power-on. Read once, cleared. */
static bool back_asked(void) {
#ifdef FRANK_HOST
    return false;
#else
    static int back = -1;
    if (back < 0) {
        back = watchdog_hw->scratch[PLAYER_SCRATCH] == PLAYER_BACK;
        if (back) watchdog_hw->scratch[PLAYER_SCRATCH] = 0;
    }
    return back;
#endif
}

static bool launch_pending(void) { return frank_launch_installed() && cfg.launch_auto && !back_asked(); }

void welcome_begin(void) {
    on = cfg.welcome || launch_pending();      /* the countdown shows on the first screen */
    skipped = false;
    if (!on) return;
    const int W = vid_cols();
    term_window(0, 0, W, vid_rows());
    term_attr(A_TEXT);
    term_clear();
    term_show_cursor(false);
    _Static_assert(LOGO_COLS * LOGO_ROWS <= VID_USER_GLYPHS, "the logo takes more glyphs than there are");
    logo(0, 0, A_BRITE);
    char s[160];
    snprintf(s, sizeof s, "frank-dev %s, frank-sdk %s", FW_VERSION, FRANK_SDK_VERSION);
    scr_puts(0, 5, s, A_TEXT);
    scr_puts(0, 6, "FRANK board (" FRANK_BOARD_ID " pinout), RP2350", A_TEXT);
    snprintf(s, sizeof s, "%s Cortex-M33 x2, %d MHz", chip_name(), FRANK_CPU_MHZ);
    scr_puts(0, 8, s, A_TEXT);
    /* the ID string at the bottom, as AMI's "62-0100-001169-00101111-..." */
    char date[12];
    bios_date(date, sizeof date);
    snprintf(s, sizeof s, "%s-%s-%s-%dMHZ-%uK-20%c%c%c%c%c%c-FRANKDEV", FW_VERSION, FRANK_BOARD_ID, chip_name(), FRANK_CPU_MHZ,
             (unsigned)(frank_psram_size() / 1024), date[6], date[7], date[0], date[1], date[3], date[4]);
    scr_puts(0, vid_rows() - 1, s, A_TEXT);
    scr_puts(0, vid_rows() - 2, "(C) 2026 Mikhail Matveev, GPL-3.0", A_TEXT);
    y = 9;
    vid_present();
}

void welcome_line(const char *fmt, ...) {
    if (!on) return;
    char s[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    if (y < vid_rows() - 4) scr_puts(0, y++, s, A_TEXT);
    vid_present();
}

/* the memory, counted up as a BIOS does (a key ends the count) */
static void count_memory(void) {
    const unsigned total = 520 + (unsigned)(frank_psram_size() / 1024);
    const int ly = y++;
    char s[48];
    for (unsigned k = 0; k <= total;) {
        snprintf(s, sizeof s, "%uKB OK", k);
        scr_fill(0, ly, 20, 1, ' ', A_TEXT);
        scr_puts(0, ly, s, A_TEXT);
        if (k == total) break;
        if (screen_wait(12)) {
            skipped = true;
            k = total;
            continue;
        }
        k = k + 256 > total ? total : k + 256;
    }
    vid_present();
}

/* ---- screen two ---- */

static void cell_pair(int x, int yy, int lw, const char *label, const char *value) {
    char s[96];
    snprintf(s, sizeof s, "%-*s: %s", lw, label, value);
    scr_puts(x, yy, s, A_BRITE);
}

static void config_table(void) {
    const int W = vid_cols(), H = vid_rows();
    const int w = W > 80 ? 76 : 74, x = (W - w) / 2, mid = x + w / 2, y0 = 0;
    /* the title, then five rows, a line, four rows: no blank rows */
    const int top = y0 + 3, sep = top + 5, bot = sep + 1, h = bot + 4 - y0 + 1;
    (void)H;
    term_attr(A_TEXT);
    term_clear();
    for (int i = x + 1; i < x + w - 1; i++) {
        scr_put(i, y0, 0x2550, A_BRITE);
        scr_put(i, y0 + 2, 0x2550, A_BRITE);
        scr_put(i, sep, 0x2500, A_BRITE);
        scr_put(i, y0 + h - 1, 0x2550, A_BRITE);
    }
    for (int j = y0 + 1; j < y0 + h - 1; j++) scr_put(x, j, 0x2551, A_BRITE), scr_put(x + w - 1, j, 0x2551, A_BRITE);
    for (int j = y0 + 3; j < y0 + h - 1; j++) scr_put(mid, j, j == sep ? 0x253C : 0x2502, A_BRITE);
    scr_put(x, y0, 0x2554, A_BRITE), scr_put(x + w - 1, y0, 0x2557, A_BRITE);
    scr_put(x, y0 + 2, 0x2560, A_BRITE), scr_put(x + w - 1, y0 + 2, 0x2563, A_BRITE);
    scr_put(mid, y0 + 2, 0x2564, A_BRITE);
    scr_put(x, sep, 0x255F, A_BRITE), scr_put(x + w - 1, sep, 0x2562, A_BRITE);
    scr_put(x, y0 + h - 1, 0x255A, A_BRITE), scr_put(x + w - 1, y0 + h - 1, 0x255D, A_BRITE);
    scr_put(mid, y0 + h - 1, 0x2567, A_BRITE);
    /* the cursor blinks one line under the table while the screen waits */
    vid_cursor(x, y0 + h, true);
    const char *title = "System Configuration";
    scr_puts(x + (w - utf8_len(title)) / 2, y0 + 1, title, A_BRITE);

    char v[48], date[12];
    const int lx = x + 2, rx = mid + 2, lw = 17, rw = 17;     /* the right: 14 cells of value */
    bios_date(date, sizeof date);
    /* the top half: the machine */
    cell_pair(lx, top, lw, "Main Processor", chip_name());
    snprintf(v, sizeof v, "%d MHz", FRANK_CPU_MHZ);
    cell_pair(lx, top + 1, lw, "Processor Clock", v);
    snprintf(v, sizeof v, "HDMI %s", vid_res() == VID_800x600 ? "800x600" : "640x480");
    cell_pair(lx, top + 2, lw, "Display Type", v);
    cell_pair(lx, top + 3, lw, "Keyboard", keyboard_name());
    cell_pair(lx, top + 4, lw, "ROM-BIOS Date", date);

    cell_pair(rx, top, rw, "Base Memory Size", "520 KB");
    snprintf(v, sizeof v, "%u KB", (unsigned)(frank_psram_size() / 1024));
    cell_pair(rx, top + 1, rw, "Ext. Memory Size", v);
    card_info(v, sizeof v);
    cell_pair(rx, top + 2, rw, "Disk C: (SD)", v);
    if (fsx_drive_ready(1)) snprintf(v, sizeof v, "USB %lu MB", (unsigned long)(frank_usb_disk_sectors() / 2048));
    else snprintf(v, sizeof v, frank_usb_disk_present() ? "Unmounted" : "None");
    cell_pair(rx, top + 3, rw, "Disk D: (USB)", v);
    cell_pair(rx, top + 4, rw, "Serial Port", console_name());


    /* the bottom half: clocks and the rest */
    snprintf(v, sizeof v, "%u KB", flash_kb());
    cell_pair(lx, bot, lw, "Flash ROM", v);
#ifdef FRANK_FLASH_MHZ
    snprintf(v, sizeof v, "%d MHz", FRANK_FLASH_MHZ);
#else
    snprintf(v, sizeof v, "Default");
#endif
    cell_pair(lx, bot + 1, lw, "Flash Clock", v);
#ifdef FRANK_PSRAM_MHZ
    snprintf(v, sizeof v, "%d MHz", FRANK_PSRAM_MHZ);
#else
    snprintf(v, sizeof v, "Default");
#endif
    cell_pair(lx, bot + 2, lw, "PSRAM Clock", v);
    cell_pair(lx, bot + 3, lw, "SRAM", "520KB");

    cell_pair(rx, bot, rw, "Sound", audio_output_name());
    frank_rtc_time_t t;
    if (clock_now(&t)) snprintf(v, sizeof v, "%s", clock_chip());
    else snprintf(v, sizeof v, "%s, not set", clock_chip());
    cell_pair(rx, bot + 1, rw, "Real-Time Clock", v);
    cell_pair(rx, bot + 2, rw, "Network", net_state_text());
    vid_present();
}

void welcome_end(void) {
    if (!on) return;
    count_memory();
    welcome_line("%s", "");
    welcome_line("Press Win+F12 to run Setup");
    if (!skipped) screen_wait(1500);
    config_table();
    screen_wait(skipped ? 1200 : 3000);
    vid_cursor(0, 0, false);
    term_attr(A_TEXT);
    term_clear();
    vid_present();
}

/* ---- a launched firmware, started again ---- */

void welcome_launch(void) {
    if (!launch_pending()) return;
    const char *name = cfg.launch[0] ? fsx_name(cfg.launch) : "the firmware";
    /* the screen behind darkened (dark grey on black), and put back after */
    const int ncells = vid_cols() * vid_rows();
    uint32_t *behind = malloc((size_t)ncells * sizeof *behind);
    if (behind) {
        uint32_t *c = vid_cells();
        memcpy(behind, c, (size_t)ncells * sizeof *behind);
        for (int i = 0; i < ncells; i++) c[i] = VID_CELL(VID_CELL_GLYPH(c[i]), 0x08);
    }
    ui_win_t w;
    const int ww = 52;
    ui_win_center(&w, ww, 8, UI_DIALOG.frame, "Starting", true);
    char s[96];
    snprintf(s, sizeof s, "%.40s", name);
    scr_puts(w.x + (ww - utf8_len(s)) / 2, w.y + 2, s, 0x71);     /* blue on grey: white on it is hard to read */
    const char *hint = "Press any key for frank-dev instead.";
    scr_puts(w.x + (ww - utf8_len(hint)) / 2, w.y + 5, hint, UI_DIALOG.text);
    bool stopped = false;
    for (int t = 40; t > 0 && !stopped; t--) {          /* tenths of a second */
        snprintf(s, sizeof s, "starts in %d second%s", (t + 9) / 10, (t + 9) / 10 == 1 ? " " : "s");
        scr_fill(w.x + 2, w.y + 3, ww - 4, 1, ' ', UI_DIALOG.text);
        scr_puts(w.x + (ww - utf8_len(s)) / 2, w.y + 3, s, UI_DIALOG.text);
        stopped = screen_wait(100);
    }
    if (!stopped) {
        scr_fill(w.x + 2, w.y + 3, ww - 4, 3, ' ', UI_DIALOG.text);
        scr_puts(w.x + (ww - 11) / 2, w.y + 3, "Starting...", UI_DIALOG.text);
        vid_present();
        frank_launch_boot();
    }
    ui_win_close(&w);
    if (behind) {
        memcpy(vid_cells(), behind, (size_t)ncells * sizeof *behind);
        free(behind);
    }
    cfg.launch_auto = false;                            /* not at boot any more */
    config_save();
    skipped = true;
    if (!cfg.welcome) on = false;                       /* the screens were on for this only */
    vid_present();
}
