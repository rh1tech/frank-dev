/*
 * frank-dev — the settings file (see settings.h). An INI file people can edit:
 * "key = value" lines under [sections]; unknown keys are ignored, missing
 * ones keep their defaults.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "ff.h"

config_t cfg;

static const char *const outs[] = {"auto", "i2s", "pwm", "hdmi"};
static const char *const fonts[] = {"vga", "terminus"};
static const char *const switches[] = {"alt+shift", "ctrl+shift", "alt+space"};

static bool yes(const char *v) { return !strcasecmp(v, "yes") || !strcasecmp(v, "on") || !strcmp(v, "1") || !strcasecmp(v, "true"); }

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void set(const char *sec, const char *k, const char *v) {
    if (!strcasecmp(sec, "screen") && !strcasecmp(k, "resolution")) cfg.res = atoi(v) == 800 ? 800 : 640;
    else if (!strcasecmp(sec, "screen") && !strcasecmp(k, "font")) {
        for (int i = 0; i < 2; i++)
            if (!strcasecmp(v, fonts[i])) cfg.font = i;
    } else if (!strcasecmp(sec, "keyboard") && !strcasecmp(k, "switch")) {
        for (int i = 0; i < 3; i++)
            if (!strcasecmp(v, switches[i])) cfg.kbd_switch = i;
    }
    else if (!strcasecmp(sec, "audio") && !strcasecmp(k, "output")) {
        for (int i = 0; i < 4; i++)
            if (!strcasecmp(v, outs[i])) cfg.audio_out = i;
    } else if (!strcasecmp(sec, "audio") && !strcasecmp(k, "volume")) cfg.volume = clampi(atoi(v), 0, 100);
    else if (!strcasecmp(sec, "editor") && !strcasecmp(k, "tab")) cfg.tab = clampi(atoi(v), 1, 16);
    else if (!strcasecmp(sec, "editor") && !strcasecmp(k, "tabs")) cfg.use_tabs = yes(v);
    else if (!strcasecmp(sec, "editor") && !strcasecmp(k, "autoindent")) cfg.autoindent = yes(v);
    else if (!strcasecmp(sec, "commander") && !strcasecmp(k, "hidden")) cfg.show_hidden = yes(v);
    else if (!strcasecmp(sec, "boot") && !strcasecmp(k, "welcome")) cfg.welcome = yes(v);
    else if (!strcasecmp(sec, "boot") && !strcasecmp(k, "firmware")) snprintf(cfg.launch, sizeof cfg.launch, "%s", v);
    else if (!strcasecmp(sec, "boot") && !strcasecmp(k, "start")) cfg.launch_auto = yes(v);
    else if (!strcasecmp(sec, "boot") && !strcasecmp(k, "size")) cfg.launch_size = strtoul(v, NULL, 10);
    else if (!strcasecmp(sec, "boot") && !strcasecmp(k, "stamp")) cfg.launch_stamp = strtoul(v, NULL, 16);
    else if (!strcasecmp(sec, "wifi") && !strcasecmp(k, "ssid")) snprintf(cfg.wifi_ssid, sizeof cfg.wifi_ssid, "%s", v);
    else if (!strcasecmp(sec, "wifi") && !strcasecmp(k, "password")) snprintf(cfg.wifi_pass, sizeof cfg.wifi_pass, "%s", v);
    else if (!strcasecmp(sec, "time") && !strcasecmp(k, "zone")) cfg.tz_min = tz_parse(v);
    else if (!strcasecmp(sec, "time") && !strcasecmp(k, "ntp")) cfg.ntp_boot = yes(v);
    else if (!strcasecmp(sec, "uf2") && !strcasecmp(k, "target")) snprintf(cfg.uf2_target, sizeof cfg.uf2_target, "%s", v);
    else if (!strcasecmp(sec, "uf2") && !strcasecmp(k, "cpu")) cfg.uf2_cpu = clampi(atoi(v), 0, 504);
    else if (!strcasecmp(sec, "uf2") && !strcasecmp(k, "psram")) cfg.uf2_psram = clampi(atoi(v), 0, 168);
    else if (!strcasecmp(sec, "uf2") && !strcasecmp(k, "flash")) cfg.uf2_flash = clampi(atoi(v), 0, 133);
}

/* "+3", "-5:30", "+05:45", "UTC+2" as minutes east of UTC */
int tz_parse(const char *v) {
    if (!strncasecmp(v, "utc", 3) || !strncasecmp(v, "gmt", 3)) v += 3;
    int sign = 1;
    if (*v == '+') v++;
    else if (*v == '-') sign = -1, v++;
    int h = 0, m = 0;
    while (*v >= '0' && *v <= '9') h = h * 10 + (*v++ - '0');
    if (*v == ':' || *v == '.') {
        v++;
        while (*v >= '0' && *v <= '9') m = m * 10 + (*v++ - '0');
    }
    return clampi(sign * (h * 60 + m), -12 * 60, 14 * 60);
}

void tz_text(int tz, char *out) {
    const int a = tz < 0 ? -tz : tz;
    if (a % 60) snprintf(out, 12, "%c%d:%02d", tz < 0 ? '-' : '+', (a / 60) % 100, a % 60);
    else snprintf(out, 12, "%c%d", tz < 0 ? '-' : '+', (a / 60) % 100);
}

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
    return s;
}

void config_load(void) {
    memset(&cfg, 0, sizeof cfg);
    cfg.res = 640;
    cfg.volume = 80;
    cfg.tab = 4;
    cfg.autoindent = true;
    cfg.welcome = true;
    FIL f;
    if (f_open(&f, CONFIG_PATH, FA_READ) != FR_OK) return;
    char line[160], sec[24] = "";
    while (f_gets(line, sizeof line, &f)) {
        char *s = trim(line);
        if (!*s || *s == ';' || *s == '#') continue;
        if (*s == '[') {
            char *e = strchr(s, ']');
            if (e) *e = 0;
            snprintf(sec, sizeof sec, "%s", trim(s + 1));
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        /* a ';' or '#' after a space is a comment ("tab = 4   ; spaces") */
        for (char *c = eq + 1; *c; c++)
            if ((*c == ';' || *c == '#') && (c[-1] == ' ' || c[-1] == '\t')) {
                *c = 0;
                break;
            }
        set(sec, trim(s), trim(eq + 1));
    }
    f_close(&f);
}

bool config_save(void) {
    f_mkdir("/.config");
    f_mkdir("/.config/frankdev");
    FIL f;
    if (f_open(&f, CONFIG_PATH, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    f_printf(&f, "; frank-dev settings: written by the menus, and fine to edit by hand\n\n");
    f_printf(&f, "[screen]\nresolution = %d        ; 640 (640x480, 80x30) or 800 (800x600, 100x37)\n", cfg.res);
    f_printf(&f, "font = %s              ; vga (frank-linux's) or terminus (smooth)\n\n", fonts[clampi(cfg.font, 0, 1)]);
    f_printf(&f, "[keyboard]\nswitch = %s       ; RU/EN: alt+shift, ctrl+shift or alt+space\n\n", switches[clampi(cfg.kbd_switch, 0, 2)]);
    f_printf(&f, "[audio]\noutput = %s        ; auto, i2s, pwm or hdmi (HDMI only)\nvolume = %d\n\n",
             outs[clampi(cfg.audio_out, 0, 3)], cfg.volume);
    f_printf(&f, "[editor]\ntab = %d\ntabs = %s           ; yes: Tab inserts a tab character\nautoindent = %s\n\n",
             cfg.tab, cfg.use_tabs ? "yes" : "no", cfg.autoindent ? "yes" : "no");
    f_printf(&f, "[commander]\nhidden = %s         ; show hidden and dot files\n\n", cfg.show_hidden ? "yes" : "no");
    f_printf(&f, "[boot]\nwelcome = %s        ; the two BIOS screens at power-on\n", cfg.welcome ? "yes" : "no");
    f_printf(&f, "firmware = %s\nstart = %s           ; the firmware above at power-on, after 4 s (a key there: no)\n",
             cfg.launch, cfg.launch_auto ? "yes" : "no");
    f_printf(&f, "size = %lu\nstamp = %lx           ; the file when it was written into the flash\n\n",
             cfg.launch_size, cfg.launch_stamp);
    f_printf(&f, "[wifi]\nssid = %s\npassword = %s\n\n", cfg.wifi_ssid, cfg.wifi_pass);
    char tz[12];
    tz_text(cfg.tz_min, tz);
    f_printf(&f, "[time]\nzone = %s              ; hours (and minutes) east of UTC: +3, -5, +5:30\n", tz);
    f_printf(&f, "ntp = %s              ; the clock set from the internet at boot\n\n", cfg.ntp_boot ? "yes" : "no");
    f_printf(&f, "[uf2]\ntarget = %s          ; Make firmware's last board (empty: this one)\n", cfg.uf2_target);
    f_printf(&f, "cpu = %d\npsram = %d\nflash = %d           ; its clocks, MHz (0: the board's own)\n", cfg.uf2_cpu,
             cfg.uf2_psram, cfg.uf2_flash);
    const bool ok = f_close(&f) == FR_OK;
    return ok;
}
