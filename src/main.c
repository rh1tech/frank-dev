/*
 * frank-dev — a C workstation for the FRANK boards: a commander, an IDE and an
 * on-board C compiler.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Core 1 draws the text screen (src/video); core 0 runs everything else: the
 * commander is the main loop (src/cmdr). Text is UTF-8 throughout.
 *
 * Console (USB CDC, ~C name args~), for the bench and scripted tests:
 *   screen          the text screen as UTF-8 text
 *   key NAME...     keys typed: enter esc tab f1..f12 up c-s a-x s-up x
 *   type TEXT       text typed (UTF-8; \r Enter, \t Tab)
 *   mode 640|800    the resolution
 *   gfx             the graphics mode, and PSRAM rows not ready in time
 *   put PATH SIZE   a file to the card (tools/upload.py); get PATH: one from it (tools/download.py)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico.h"
#include "frank/platform.h"
#include "frank/input.h"
#include "frank/storage.h"
#include "pico/stdlib.h"

#include "api/audio.h"
#include "api/guard.h"
#include "cmdr/cmdr.h"
#include "kbd/kbd.h"
#include "net/net.h"
#include "sys/clock.h"
#include "sys/settings.h"
#include "sys/sys.h"
#include "sys/welcome.h"
#include "term/term.h"
#include "ui/setup.h"
#include "util/text.h"
#include "video/vid.h"

static void cmd_screen(const char *a) {
    (void)a;
    const int W = vid_cols(), H = vid_rows();
    printf("SCREEN %dx%d\n", W, H);
    for (int y = 0; y < H; y++) {
        char line[VID_MAX_COLS * 4 + 1];
        int o = 0;
        for (int x = 0; x < W; x++) o += utf8_put(scr_get_cp(x, y), &line[o]);
        while (o > 0 && line[o - 1] == ' ') o--;
        line[o] = 0;
        printf("%s\n", line);
    }
    printf("END SCREEN\n");
}

static void cmd_key(const char *a) {
    char w[24];
    while (*a) {
        while (*a == ' ') a++;
        int n = 0;
        while (*a && *a != ' ' && n < 23) w[n++] = *a++;
        w[n] = 0;
        if (n && !kbd_push_name(w)) printf("key: unknown %s\n", w);
    }
}

static void cmd_type(const char *a) {
    uint32_t cp;
    while ((cp = utf8_next(&a)) != 0) {
        if (cp == '\\' && (*a == 'r' || *a == 't' || *a == '\\')) {
            const char e = *a++;
            kbd_push(e == 'r' ? KEY_ENTER : e == 't' ? KEY_TAB : '\\', 0);
        } else {
            kbd_push(cp, 0);
        }
    }
}

static void cmd_gfx(const char *a) {
    (void)a;
    const vid_gfx_t *g = vid_gfx();
    if (g) printf("gfx: %dx%d, %d bits, %s%s; rows missed %lu\n", g->w, g->h, g->bpp, g->psram ? "PSRAM" : "SRAM",
                  g->doubled ? ", two buffers" : "", (unsigned long)vid_gfx_misses());
    else printf("gfx: text mode; rows missed %lu\n", (unsigned long)vid_gfx_misses());
}

static void cmd_net(const char *a) {
    (void)a;
    net_status_t s;
    net_cached(&s);
    printf("net: %s%s%s%s%s\n", net_state_text(), s.version[0] ? ", " : "", s.version, s.wifi ? ", " : "",
           s.wifi ? s.ssid : "");
    if (s.wifi) printf("net: ip %s\n", s.ip);
    uint32_t n;
    const char *l;
    net_debug(&n, &l);
    printf("net: %lu bytes from the module, the last line \"%s\"\n", (unsigned long)n, l);
}

static void cmd_keys(const char *a) {
    (void)a;
    static const char *const names[] = {"none seen", "USB", "PS/2"};
    printf("keyboard: %s\n", names[frank_input_keyboard() % 3]);
    frank_input_report();
}

#ifndef FRANK_HOST
/* "~C crash [fault|panic]~": the blue screen, for the bench */
static void cmd_crash(const char *a) {
    while (*a == ' ') a++;
    if (!strncmp(a, "panic", 5)) panic("Out of memory (a test: ~C crash panic~)");
    printf("crash: a fault at address 0\n");
    stdio_flush();
    *(volatile uint32_t *)0x00000000u = 0xDEADu;     /* the boot ROM: a bus error */
}
#endif

static void cmd_mode(const char *a) { sys_request_res(atoi(a) == 800 ? VID_800x600 : VID_640x480); }

/* "~C put PATH SIZE~", then SIZE raw bytes: a file to the card, with its
 * directories (frank-dos's console_put, after frank-ecat's; tools/upload.py).
 * The sender waits for a "+" after every 512 bytes, as they are written. */
static void cmd_put(const char *a) {
    char path[200];
    unsigned size;
    if (sscanf(a, "%199s %u", path, &size) != 2) {
        printf("PUT FAIL usage: put PATH SIZE\n");
        return;
    }
    for (char *p = path + 1; *p; p++)
        if (*p == '/') {
            *p = 0;
            f_mkdir(path);
            *p = '/';
        }
    static FIL f;
    if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        printf("PUT FAIL open %s\n", path);
        return;
    }
    printf("PUT READY %u\n", size);
    static uint8_t buf[512];
    unsigned got = 0, n = 0;
    uint32_t sum = 0;
    bool ok = true;
    while (got < size) {
        const int c = getchar_timeout_us(3000000);
        if (c < 0) {
            ok = false;
            break;
        }
        buf[n++] = (uint8_t)c;
        sum = sum * 31 + (uint8_t)c;
        got++;
        if (n == sizeof buf || got == size) {
            UINT w;
            if (f_write(&f, buf, n, &w) != FR_OK || w != n) {
                ok = false;
                break;
            }
            n = 0;
            frank_watchdog_feed();
            putchar('+');
            stdio_flush();
        }
    }
    f_close(&f);
    printf(ok ? "\nPUT OK %u %08lx\n" : "\nPUT FAIL at %u %08lx\n", got, (unsigned long)sum);
}

/* "~C get PATH~": a file from the card, as hex lines of 64 bytes between
 * "GET size" and "GET END sum" (the sum as put's; tools/download.py) */
static void cmd_get(const char *a) {
    while (*a == ' ') a++;
    static FIL f;
    if (f_open(&f, a, FA_READ) != FR_OK) {
        printf("GET FAIL open %s\n", a);
        return;
    }
    printf("GET %lu\n", (unsigned long)f_size(&f));
    static uint8_t buf[64];
    UINT n;
    uint32_t sum = 0;
    while (f_read(&f, buf, sizeof buf, &n) == FR_OK && n) {
        char line[2 * sizeof buf + 2];
        for (UINT i = 0; i < n; i++) {
            static const char hx[] = "0123456789abcdef";
            line[2 * i] = hx[buf[i] >> 4], line[2 * i + 1] = hx[buf[i] & 15];
            sum = sum * 31 + buf[i];
        }
        line[2 * n] = '\n', line[2 * n + 1] = 0;
        fputs(line, stdout);
        frank_watchdog_feed();
    }
    f_close(&f);
    printf("GET END %08lx\n", (unsigned long)sum);
}

/* "spi" -> "SPI", "i2s" -> "I2S": the drivers' names as the boot screen shows them */
static const char *sd_upper(const char *s) {
    static char b[2][24];
    static int k;
    char *o = b[k ^= 1];
    int i = 0;
    for (; s[i] && i < 23; i++) o[i] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]);
    o[i] = 0;
    return o;
}
static const char *sd_name(void) { return sd_upper(frank_sd_driver()); }

int main(void) {
    frank_init(FW_NAME, FW_VERSION);
    frank_console_add("screen", cmd_screen, "the text screen as text (UTF-8)");
    frank_console_add("key", cmd_key, "NAME...: keys typed (enter esc f1 c-s a-x s-up x ...)");
    frank_console_add("type", cmd_type, "TEXT: typed (UTF-8; \\r Enter, \\t Tab)");
    frank_console_add("net", cmd_net, "the network: the module, the Wi-Fi, the address");
    frank_console_add("gfx", cmd_gfx, "the graphics mode, and PSRAM rows not ready in time");
    frank_console_add("keys", cmd_keys, "the keyboard as far as the input driver knows, the last events");
#ifndef FRANK_HOST
    frank_console_add("crash", cmd_crash, "[fault|panic]: crash on purpose (the blue screen; the board restarts)");
#endif
    frank_console_add("mode", cmd_mode, "640|800: the screen's resolution");
    frank_console_add("get", cmd_get, "PATH: a file from the card as hex lines (tools/download.py)");
    frank_console_add("put", cmd_put, "PATH SIZE: a file to the card, then SIZE bytes (tools/upload.py)");

    frank_crumb(STAGE_BOOT, 0);
    vid_init(VID_640x480);
    kbd_init();
    frank_launch_core1(vid_core1_main);
    const FRESULT sd = frank_sd_mount();
    config_load();
    if (cfg.res == 800) vid_set_res(VID_800x600);
    vid_set_font(cfg.font);
    kbd_set_switch(cfg.kbd_switch);

    /* the first boot screen, the parts as they come up */
    welcome_begin();
    if (sd == FR_OK) {
        FATFS *f;
        DWORD fre;
        f_getfree("", &fre, &f);
        welcome_line("Checking SD card (%s) .. %s, %lu MB", sd_name(),
                     f->fs_type == FS_EXFAT ? "exFAT" : f->fs_type == FS_FAT32 ? "FAT32" : "FAT",
                     (unsigned long)((unsigned long long)(f->n_fatent - 2) * f->csize * 512 >> 20));
    } else {
        welcome_line("Checking SD card (%s) .. not found (%d)", sd_name(), sd);
    }
    clock_init();
    frank_rtc_time_t t;
    if (clock_now(&t)) welcome_line("Real-Time Clock %s .. %04u-%02u-%02u %02u:%02u", clock_chip(), t.year, t.mon, t.day, t.hour, t.min);
    else welcome_line("Real-Time Clock %s .. not set", clock_chip());
    sys_init();
    guard_init();
    audio_init();
    if (!strcmp(audio_output_name(), "HDMI only")) welcome_line("Sound .. HDMI only");
    else welcome_line("Sound .. HDMI and %s", audio_output_name());
    net_init();
    welcome_line("Network module (ESP-01) .. reset");
#if FRANK_USB_HOST
    welcome_line("USB host .. %s, keyboard, mouse, stick (D:)", FRANK_USB_HOST == 2 ? "PIO-USB" : "native port");
#else
    welcome_line("USB host .. none in this build (USB console)");
#endif
    kbd_set_hotkey(setup_open);         /* Win+F12, from anywhere from now on */

    frank_watchdog_start(4000);
    frank_boot_ok();
    if (sd != FR_OK) printf("SD: not mounted (%d)\n", sd);
    welcome_launch();                   /* a launched firmware: 4 s, then it (a key: frank-dev) */
    welcome_end();                      /* the memory count, then the configuration table */
    cmdr_run();
}
