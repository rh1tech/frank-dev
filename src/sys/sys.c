/*
 * frank-dev — the system loop (see sys.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "sys.h"

#include <stdio.h>

#include "frank/platform.h"
#include "pico/stdlib.h"
#include "sys/clock.h"
#include "net/net.h"
void music_service(void);   /* media/music.c: the background music's decoder */
#include "sys/settings.h"
#include "video/vid.h"

static void (*idle_fn)(void);
static void (*redraw_fn)(void);
static volatile int want_res = -1;
static uint32_t last_idle;

void sys_init(void) {}

void sys_set_idle(void (*fn)(void)) { idle_fn = fn; }
void (*sys_get_idle(void))(void) { return idle_fn; }
void sys_set_redraw(void (*fn)(void)) { redraw_fn = fn; }
void sys_request_res(int res) { want_res = res; }

void sys_poll(void) {
    vid_present();
    frank_crumb_tick();
    frank_watchdog_feed();
    frank_console_poll(NULL, NULL);
    frank_prof_dump_if_done();      /* the console's "prof": its samples, once taken */
    kbd_poll();
    clock_tick();
    net_poll();
#ifndef FRANK_PLAYER
    music_service();
#endif
    /* the boot's clock from the internet, outside the network's own calls */
    static bool in_ntp;
    if (!in_ntp && net_ntp_due()) {
        in_ntp = true;
        printf("ntp: %s\n", net_time_sync() ? net_error() : "the clock is set");
        in_ntp = false;
    }
    if (want_res >= 0) {
        vid_set_res((vid_res_t)want_res);
        const int r = want_res == VID_800x600 ? 800 : 640;
        if (r != cfg.res) cfg.res = r, config_save();
        want_res = -1;
        if (redraw_fn) redraw_fn();
    }
}

bool sys_key_ready(void) {
    kbd_key_t k;
    return kbd_peek(&k);
}

bool sys_key(kbd_key_t *k, int timeout_ms) {
    const uint32_t t0 = time_us_32();
    frank_crumb(STAGE_IDLE, 0);
    for (;;) {
        sys_poll();
        if (kbd_get(k)) return true;
        const uint32_t now = time_us_32();
        if (idle_fn && now - last_idle > 250000u) {
            last_idle = now;
            idle_fn();
        }
        if (timeout_ms >= 0 && now - t0 >= (uint32_t)timeout_ms * 1000u) return false;
        busy_wait_us_32(200);
    }
}
