/*
 * frank-dev — the settings (/.config/frankdev/settings.ini): read at boot,
 * written whenever one is changed from a menu.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>

#define CONFIG_PATH "/.config/frankdev/settings.ini"

typedef struct {
    int res;                /* 640 or 800 */
    int font;               /* VID_FONT_*: 0 frank-linux's (VGA), 1 Terminus */
    int kbd_switch;         /* KBD_SWITCH_*: 0 Alt+Shift, 1 Ctrl+Shift, 2 Alt+Space */
    int audio_out;          /* frank_audio_out_t: 0 auto, 1 I2S, 2 PWM, 3 HDMI only */
    int volume;             /* 0..100 */
    int tab;                /* editor tab width, 1..16 */
    bool use_tabs;          /* Tab inserts a tab character */
    bool autoindent;
    bool show_hidden;       /* commander: hidden and dot files */
    bool welcome;           /* the two boot screens */
    char launch[256];       /* the UF2 launched last (frank/launch.h), "" for none */
    bool launch_auto;       /* started at every boot after a countdown (a key there turns it off) */
    unsigned long launch_size, launch_stamp;   /* the file then: its size, FAT date << 16 | time */
    char wifi_ssid[33];
    char wifi_pass[65];
    int tz_min;             /* the time zone: minutes east of UTC (+180 for UTC+3) */
    bool ntp_boot;          /* the clock set from the internet once the Wi-Fi joins at boot */
    char uf2_target[16];    /* Make firmware's last board: a player's id ("M1-vga"), "" this board */
    int uf2_cpu, uf2_psram, uf2_flash;   /* and its clocks, MHz (0: the board's own) */
} config_t;

extern config_t cfg;

void config_load(void);     /* defaults, then the file if there is one */
bool config_save(void);
int tz_parse(const char *v);         /* "+3", "-5:30" as minutes east of UTC */
void tz_text(int tz, char *out);     /* and back: out of 12 bytes */
