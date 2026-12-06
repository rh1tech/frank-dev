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
    char wifi_ssid[33];
    char wifi_pass[65];
} config_t;

extern config_t cfg;

void config_load(void);     /* defaults, then the file if there is one */
bool config_save(void);
