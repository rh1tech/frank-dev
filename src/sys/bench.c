/*
 * frank-dev — the bench's console commands, for frank-dev and the player
 * (src/player): the screen as text, keys and text typed, files to and from
 * the card, the video and input state.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Console (USB CDC, ~C name args~), for the bench and scripted tests:
 *   screen          the text screen as UTF-8 text
 *   key NAME...     keys typed: enter esc tab f1..f12 up c-s a-x s-up x
 *   type TEXT       text typed (UTF-8; \r Enter, \t Tab)
 *   mode 640|800    the resolution
 *   gfx             the graphics mode, and PSRAM rows not ready in time
 *   put PATH SIZE   a file to the card (tools/upload.py); get PATH: one from it (tools/download.py)
 */
#include "bench.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico.h"
#include "ff.h"
#include "frank/platform.h"
#include "frank/input.h"
#include "pico/stdlib.h"

#include "kbd/kbd.h"
#include "net/net.h"
#include "sys/sys.h"
#include "term/term.h"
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
    printf("net: %lu bytes from the module at %u baud, the last line \"%s\"\n", (unsigned long)n, net_baud(), l);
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
    /* the size is the last word, the path all before it: a path may have spaces */
    char path[256];
    unsigned size;
    const char *sp = strrchr(a, ' ');
    const size_t pn = sp ? (size_t)(sp - a) : 0;
    if (!sp || !pn || pn >= sizeof path || sscanf(sp + 1, "%u", &size) != 1) {
        printf("PUT FAIL usage: put PATH SIZE\n");
        return;
    }
    memcpy(path, a, pn);
    path[pn] = 0;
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

void bench_init(void) {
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

}
