/*
 * frank-dev — Setup (see setup.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The sheet is 38 cells wide, so that it fits a program's 320x240 screen (40
 * x 15 cells): there the rows scroll; on the text screen they all show, with
 * three more lines for the firmware and the board.
 * It is drawn through the canvas (canvas.h), so it looks the same over the
 * commander and over a game. The rows that open a dialog (the network, the
 * clock) do so on the text screen only.
 */
#include "setup.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico.h"
#include "pico/stdlib.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "api/audio.h"
#include "canvas.h"
#include "fs/fsx.h"
#include "kbd/kbd.h"
#include "net/net.h"
#include "sys/clock.h"
#include "sys/settings.h"
#include "sys/sys.h"
#include "term/term.h"
#include "ui/ui.h"
#include "util/text.h"
#include "video/vid.h"

/* colours (the dialog's: black on grey, white for the chosen row) */
#define A_SHEET  0x70
#define A_LABEL  0x70
#define A_VALUE  0x71      /* blue on grey */
#define A_SEL    0x1F      /* white on blue: the row under the bar */
#define A_DIM    0x78
#define A_HINT   0x7E

#define SHEET_W 38
#define LABEL_X 2
#define VALUE_X 17
#define VALUE_W 19

static unsigned generation;
static bool changed;          /* something to save */
static int want_res;          /* a resolution to apply when the sheet is gone; -1 none */
static int restart_target;    /* 0 the board, 1 BOOTSEL */
static bool restart_armed;    /* Enter once more restarts (over graphics, where no dialog can ask) */

unsigned setup_generation(void) { return generation; }

/* ---- the rows ---- */

typedef struct {
    const char *label;
    void (*value)(char *out, int cap);
    /* dir: -1 Left, +1 Right, 0 Enter. Returns true when the sheet must close. */
    bool (*change)(int dir);
    bool action;              /* Enter does it (no < > around the value) */
} row_t;

static int cycle(int v, int n, int dir) { return (v + n + dir) % n; }

static void v_screen(char *o, int c) {
    const int r = want_res >= 0 ? want_res : vid_res() == VID_800x600 ? 800 : 640;
    snprintf(o, (size_t)c, r == 800 ? "800x600" : "640x480");
}
static bool c_screen(int dir) {
    if (cv_in_gfx()) return false;              /* a program has the screen: later */
    const int r = want_res >= 0 ? want_res : vid_res() == VID_800x600 ? 800 : 640;
    want_res = r == 800 ? 640 : 800;
    (void)dir;
    return false;
}

static void v_font(char *o, int c) { snprintf(o, (size_t)c, vid_font() == VID_FONT_TERMINUS ? "Terminus" : "VGA"); }
static bool c_font(int dir) {
    (void)dir;
    cfg.font = vid_font() == VID_FONT_TERMINUS ? VID_FONT_VGA : VID_FONT_TERMINUS;
    vid_set_font(cfg.font);
    changed = true;
    return false;
}

static const char *const outs[] = {"Automatic", "I2S DAC", "PWM", "HDMI only"};
static void v_audio(char *o, int c) { snprintf(o, (size_t)c, "%s", outs[cfg.audio_out & 3]); }
static bool c_audio(int dir) {
    cfg.audio_out = cycle(cfg.audio_out & 3, 4, dir ? dir : 1);
    audio_apply();
    changed = true;
    return false;
}

static void v_volume(char *o, int c) { snprintf(o, (size_t)c, "%d", cfg.volume); }
static bool c_volume(int dir) {
    int v = cfg.volume + (dir ? dir : 1) * 5;
    cfg.volume = v < 0 ? 0 : v > 100 ? 100 : v;
    audio_apply();
    changed = true;
    return false;
}

static const char *const switches[] = {"Alt+Shift", "Ctrl+Shift", "Alt+Space"};
static void v_switch(char *o, int c) { snprintf(o, (size_t)c, "%s", switches[cfg.kbd_switch % 3]); }
static bool c_switch(int dir) {
    cfg.kbd_switch = cycle(cfg.kbd_switch % 3, 3, dir ? dir : 1);
    kbd_set_switch(cfg.kbd_switch);
    changed = true;
    return false;
}

#ifndef FRANK_PLAYER
static void v_hidden(char *o, int c) { snprintf(o, (size_t)c, cfg.show_hidden ? "Shown" : "Hidden"); }
static bool c_hidden(int dir) {
    (void)dir;
    cfg.show_hidden = !cfg.show_hidden;
    changed = true;
    generation++;
    return false;
}

static void v_tab(char *o, int c) { snprintf(o, (size_t)c, "%d", cfg.tab); }
static bool c_tab(int dir) {
    const int t = cfg.tab + (dir ? dir : 1);
    cfg.tab = t < 1 ? 16 : t > 16 ? 1 : t;
    changed = true;
    return false;
}

static void v_tabs(char *o, int c) { snprintf(o, (size_t)c, cfg.use_tabs ? "a tab character" : "spaces"); }
static bool c_tabs(int dir) {
    (void)dir;
    cfg.use_tabs = !cfg.use_tabs;
    changed = true;
    return false;
}

static void v_indent(char *o, int c) { snprintf(o, (size_t)c, cfg.autoindent ? "On" : "Off"); }
static bool c_indent(int dir) {
    (void)dir;
    cfg.autoindent = !cfg.autoindent;
    changed = true;
    return false;
}

static void v_welcome(char *o, int c) { snprintf(o, (size_t)c, cfg.welcome ? "Shown" : "Skipped"); }
static bool c_welcome(int dir) {
    (void)dir;
    cfg.welcome = !cfg.welcome;
    changed = true;
    return false;
}
#endif

static void v_net(char *o, int c) {
    net_status_t s;
    net_cached(&s);
    if (s.wifi) snprintf(o, (size_t)c, "%s", s.ssid);
    else snprintf(o, (size_t)c, "%s", net_state_text());
}
static bool c_net(int dir) {
    if (dir || cv_in_gfx()) return false;
    setup_network();
    return false;
}

static void v_clock(char *o, int c) {
    frank_rtc_time_t t;
    if (clock_now(&t)) snprintf(o, (size_t)c, "%04u-%02u-%02u %02u:%02u", t.year, t.mon, t.day, t.hour, t.min);
    else snprintf(o, (size_t)c, "not set (%s)", clock_chip());
}
static bool c_clock(int dir) {
    if (dir || cv_in_gfx()) return false;
    char v[24];
    frank_rtc_time_t t;
    if (!clock_now(&t)) t = (frank_rtc_time_t){2026, 1, 1, 12, 0, 0};
    snprintf(v, sizeof v, "%04u-%02u-%02u %02u:%02u", t.year, t.mon, t.day, t.hour, t.min);
    if (!ui_input("Clock", "Date and time (YYYY-MM-DD hh:mm):", v, sizeof v)) return false;
    unsigned y, mo, d, h, mi;
    if (sscanf(v, "%u-%u-%u %u:%u", &y, &mo, &d, &h, &mi) != 5) {
        ui_msg(&UI_ERROR, "Clock", "That is not a date and a time:\nYYYY-MM-DD hh:mm", "OK");
        return false;
    }
    t = (frank_rtc_time_t){(uint16_t)y, (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, 0};
    if (!clock_set(&t)) ui_msg(&UI_ERROR, "Clock", "The clock did not take it\n(no clock chip, or not a real date)", "OK");
    return false;
}

static void v_usb(char *o, int c) {
    if (fsx_drive_ready(1)) snprintf(o, (size_t)c, "D: %lu MB, Enter ejects", (unsigned long)(frank_usb_disk_sectors() / 2048));
    else if (frank_usb_disk_present()) snprintf(o, (size_t)c, "unmounted");
    else snprintf(o, (size_t)c, "none");
}
static bool c_usb(int dir) {
    if (dir || !fsx_drive_ready(1)) return false;
    fsx_drive_eject(1);
    generation++;
    return false;
}

static void v_restart(char *o, int c) {
    if (restart_armed) snprintf(o, (size_t)c, "Enter again: %s", restart_target ? "BOOTSEL" : "restart");
    else snprintf(o, (size_t)c, "%s", restart_target ? "to BOOTSEL (USB)" : "the board");
}
static bool c_restart(int dir) {
    if (dir) {
        restart_target ^= 1;
        restart_armed = false;
        return false;
    }
    if (!cv_in_gfx()) {
        if (ui_msg(&UI_DIALOG, "Restart", restart_target ? "Restart into the USB bootloader (BOOTSEL)?" : "Restart the board?",
                   "Restart|Cancel") != 0)
            return false;
    } else if (!restart_armed) {
        restart_armed = true;
        return false;
    }
    if (changed) config_save();
    frank_reboot_clean(restart_target != 0);
    return true;
}

static const row_t rows[] = {
    {"Screen", v_screen, c_screen, false},
    {"Font", v_font, c_font, false},
    {"Sound output", v_audio, c_audio, false},
    {"Volume", v_volume, c_volume, false},
    {"RU/EN keys", v_switch, c_switch, false},
#ifndef FRANK_PLAYER /* the commander's, the editor's and the boot's: not the player's (src/player) */
    {"Hidden files", v_hidden, c_hidden, false},
    {"Tab width", v_tab, c_tab, false},
    {"Tab inserts", v_tabs, c_tabs, false},
    {"Autoindent", v_indent, c_indent, false},
    {"Boot screens", v_welcome, c_welcome, false},
#endif
    {"Network", v_net, c_net, true},
    {"Clock", v_clock, c_clock, true},
    {"USB stick", v_usb, c_usb, true},
    {"Restart", v_restart, c_restart, false},
};
#define NROWS ((int)(sizeof rows / sizeof rows[0]))

/* ---- drawing ---- */

static int top, vis;          /* the first row shown, how many fit */

static void draw_row(int i, bool sel) {
    const row_t *r = &rows[i];
    const int y = 1 + i - top;
    const uint8_t a = sel ? A_SEL : A_LABEL, av = sel ? A_SEL : A_VALUE;
    cv_fill(1, y, SHEET_W - 2, 1, ' ', a);
    cv_puts(LABEL_X, y, r->label, a);
    char v[40];
    r->value(v, sizeof v);
    char line[48];
    if (r->action) snprintf(line, sizeof line, "%.*s", VALUE_W, v);
    else snprintf(line, sizeof line, "< %.*s >", VALUE_W - 4, v);
    cv_puts(VALUE_X, y, line, av);
}

static void draw_all(int sel, bool info) {
    if (sel < top) top = sel;
    if (sel >= top + vis) top = sel - vis + 1;
    if (top > NROWS - vis) top = NROWS - vis;      /* the view may be taller than last time */
    if (top < 0) top = 0;
    cv_frame(A_SHEET, true, "Setup");
    for (int i = top; i < top + vis; i++) draw_row(i, i == sel);
    if (top > 0) cv_put(SHEET_W - 1, 1, 0x25B2, A_SHEET);                 /* more above */
    if (top + vis < NROWS) cv_put(SHEET_W - 1, vis, 0x25BC, A_SHEET);     /* more below */
    if (info) {
        const int y = 1 + vis;
        cv_put(0, y, 0x255F, A_SHEET);
        cv_fill(1, y, SHEET_W - 2, 1, 0x2500, A_SHEET);
        cv_put(SHEET_W - 1, y, 0x2562, A_SHEET);
        char s[64];
        snprintf(s, sizeof s, FW_NAME " " FW_VERSION ", frank-sdk " FRANK_SDK_VERSION);
        cv_puts(LABEL_X, y + 1, s, A_DIM);
        snprintf(s, sizeof s, "%d MHz, PSRAM %u MB, %u KB free", FRANK_CPU_MHZ, (unsigned)(frank_psram_size() >> 20),
                 (unsigned)(frank_sram_free() / 1024));
        cv_puts(LABEL_X, y + 2, s, A_DIM);
    }
    const char *hint = " ← → change  Enter  Esc leaves ";
    cv_puts((SHEET_W - utf8_len(hint)) / 2, info ? vis + 4 : vis + 1, hint, A_HINT);   /* in the bottom line */
    cv_present();
}

void setup_open(void) {
    static int sel;
    const int max = cv_max_rows();
    const bool info = max >= NROWS + 6;
    vis = NROWS < max - 2 ? NROWS : max - 2;
    if (sel < 0 || sel >= NROWS) sel = 0;
    if (vis < 3) return;
    const int h = vis + 2 + (info ? 3 : 0);
    if (!cv_open(SHEET_W, h, A_SHEET)) return;
    void (*idle)(void) = sys_get_idle();       /* a clock drawn behind us would show through */
    sys_set_idle(NULL);
    changed = false, want_res = -1, restart_armed = false;
    const unsigned gen0 = generation;
    bool redraw = true;
    uint32_t last_draw = 0;
    for (;;) {
        /* a redraw after every key, and once a second (the clock, the network) */
        if (redraw || time_us_32() - last_draw > 1000000u) {
            draw_all(sel, info);
            last_draw = time_us_32();
        }
        redraw = true;
        kbd_key_t k;
        if (!sys_key(&k, 100)) {
            if (kbd_hotkey_take()) break;           /* Win+F12 again: closed */
            redraw = false;
            continue;
        }
        bool close = false;
        if (k.code == KEY_ESC) close = true;
        else if (k.code == KEY_UP) sel = (sel + NROWS - 1) % NROWS, restart_armed = false;
        else if (k.code == KEY_DOWN) sel = (sel + 1) % NROWS, restart_armed = false;
        else if (k.code == KEY_HOME) sel = 0;
        else if (k.code == KEY_END) sel = NROWS - 1;
        else if (k.code == KEY_LEFT) close = rows[sel].change(-1);
        else if (k.code == KEY_RIGHT) close = rows[sel].change(1);
        else if (k.code == KEY_ENTER || k.code == ' ') close = rows[sel].change(0);
        if (close) break;
    }
    cv_close();
    sys_set_idle(idle);
    if (changed) config_save();
    if (want_res >= 0) sys_request_res(want_res == 800 ? VID_800x600 : VID_640x480);   /* sys_poll applies, saves, redraws */
    if (changed || generation != gen0) generation = gen0 + 1;
}

/* ---- the network dialog (the commander's F9, Network; Setup's Network row) ---- */

void setup_network(void) {
    net_status_t s;
    net_status(&s);
    char t[160];
    if (!s.ready) snprintf(t, sizeof t, "Network: %s", net_state_text());
    else if (s.wifi) snprintf(t, sizeof t, "Online: %s, %s (%d dBm)", s.ssid, s.ip, s.rssi);
    else snprintf(t, sizeof t, "Offline (%s)", s.version);
    const int a = ui_msg(&UI_DIALOG, "Network", t, s.ready ? "Join...|Leave|Cancel" : "OK");
    if (!s.ready || a < 0 || a == 2) return;
    if (a == 1) {
        net_quit();
        cfg.wifi_ssid[0] = cfg.wifi_pass[0] = 0;
        config_save();
        return;
    }
    static char out[2048] FRANK_PSRAM_BSS;
    ui_win_t w;
    ui_win_center(&w, 30, 5, UI_DIALOG.frame, "Network", true);
    scr_puts(w.x + 3, w.y + 2, "Scanning...", UI_DIALOG.text);
    const int r = net_scan(out, sizeof out);
    ui_win_close(&w);
    if (r) {
        ui_msg(&UI_ERROR, "Network", net_error(), "OK");
        return;
    }
    /* the networks as menu items: SSIDs (fields from the right: an SSID may hold commas) */
    static char ssids[16][33];
    char items[16 * 48] = "";
    int n = 0;
    for (char *l = strtok(out, "\n"); l && n < 16; l = strtok(NULL, "\n")) {
        char *c = strrchr(l, ',');
        if (c) *c = 0, c = strrchr(l, ',');
        if (c) *c = 0, c = strrchr(l, ',');
        const int rssi = c ? atoi(c + 1) : 0;
        if (c) *c = 0;
        if (!*l) continue;
        snprintf(ssids[n], sizeof ssids[n], "%s", l);
        char it[48];
        snprintf(it, sizeof it, "%s%.28s\t%d dBm", n ? "|" : "", l, rssi);
        for (char *q = it + (n ? 1 : 0); *q; q++)
            if (*q == '|' || *q == '~') *q = '_';
        strncat(items, it, sizeof items - strlen(items) - 1);
        n++;
    }
    if (!n) {
        ui_msg(&UI_DIALOG, "Network", "No networks found", "OK");
        return;
    }
    const int k = ui_menu("Networks", items, -1, -1, 0);
    if (k < 0) return;
    char pass[65] = "";
    if (!ui_input("Network", "Password:", pass, sizeof pass)) return;
    ui_win_center(&w, 36, 5, UI_DIALOG.frame, "Network", true);
    scr_puts(w.x + 3, w.y + 2, "Joining...", UI_DIALOG.text);
    const int j = net_join(ssids[k], pass);
    ui_win_close(&w);
    if (j) {
        ui_msg(&UI_ERROR, "Network", net_error(), "OK");
        return;
    }
    snprintf(cfg.wifi_ssid, sizeof cfg.wifi_ssid, "%s", ssids[k]);
    snprintf(cfg.wifi_pass, sizeof cfg.wifi_pass, "%s", pass);
    config_save();
    net_cached(&s);
    snprintf(t, sizeof t, "Online: %s, %s", s.ssid, s.ip);
    ui_msg(&UI_DIALOG, "Network", t, "OK");
}
