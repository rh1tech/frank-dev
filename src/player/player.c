/*
 * frank-dev — the player: the firmware a program made on the board becomes
 * (player.h). frank-dev's run time without the commander, the IDE and the
 * compilers' front ends: the screen, the keyboard, the card, sound, the
 * network, Setup on Win+F12, the blue screen. Built twice: the C player
 * (TinyCC links the program in the flash against it and runs it, as
 * frank-dev's run does) and, with FRANK_PLAYER_LUA, the Lua one (the script
 * and its modules from the flash, as frank-dev's run x.lua).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * No boot screens: the program starts when the board is up and the USB
 * devices have had 3 s to come up (settle_usb). When it
 * ends, Enter runs it again and Esc leaves: to frank-dev's commander when
 * frank-dev launched this firmware (its sector 0 says so), else a restart.
 */
#include <stdio.h>
#include <string.h>

#include "pico.h"
#include "frank/clocks.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "hardware/vreg.h"
#include "frank/storage.h"
#include "hardware/structs/watchdog.h"
#include "pico/stdlib.h"

#include "api/audio.h"
#include "api/guard.h"
#include "cc.h"
#include "fs/fsx.h"
#include "kbd/kbd.h"
#include "net/net.h"
#include "player/player.h"
#if FRANK_PLAYER_LUA
#include "lua/lua_run.h"
#define KIND PLAYER_KIND_LUA
#else
#define KIND PLAYER_KIND_C
#endif
#include "sys/bench.h"
#include "sys/clock.h"
#include "sys/settings.h"
#include "sys/sys.h"
#include "term/term.h"
#include "ui/setup.h"
#include "video/vid.h"

extern char __flash_binary_end;

/* the program after this image, checked (NULL: none, or broken) */
static const player_app_t *find_app(const char **why) {
    const uint32_t bytes = (uint32_t)&__flash_binary_end - XIP_BASE;
    const player_app_t *a = (const player_app_t *)(XIP_BASE + PLAYER_APP_OFFSET(bytes));
    if (a->magic != PLAYER_APP_MAGIC) return *why = "There is no program in this firmware.", NULL;
    if (a->version != PLAYER_APP_VERSION) return *why = "The program was made by another frank-dev.", NULL;
    if (a->kind != KIND)
        return *why = KIND == PLAYER_KIND_LUA ? "This is the Lua player; the program is C." : "This is the C player; the program is Lua.", NULL;
    if (a->size > 12u * 1024 * 1024 || player_crc32(0, a + 1, a->size) != a->crc)
        return *why = "The program in the flash is damaged: make the UF2 again.", NULL;
    return a;
}

/* The clocks the program was made for (player.h: cpu_mhz, psram_mhz,
 * flash_mhz), right after frank_init() set the board's own and before the
 * screen, the keyboard, the sound and the rest work out their dividers.
 * The core's voltage goes with the clock (frank-sdk's boards: 504 MHz at
 * 1.65 V, 378 at 1.5, 252 at 1.1); the PSRAM is re-timed for the new clock. */
static void apply_clocks(void) {
    const uint32_t bytes = (uint32_t)&__flash_binary_end - XIP_BASE;
    const player_app_t *a = (const player_app_t *)(XIP_BASE + PLAYER_APP_OFFSET(bytes));
    if (a->magic != PLAYER_APP_MAGIC) return;
    const unsigned cpu = a->cpu_mhz ? a->cpu_mhz : FRANK_CPU_MHZ;
    const unsigned flash = a->flash_mhz ? a->flash_mhz : FRANK_FLASH_MHZ;
    const unsigned psram = a->psram_mhz ? a->psram_mhz : FRANK_PSRAM_MHZ;
    if (cpu == FRANK_CPU_MHZ && flash == FRANK_FLASH_MHZ && psram == FRANK_PSRAM_MHZ) return;
    if ((cpu != 252 && cpu != 378 && cpu != 504) || flash < 20 || flash > 133 || psram < 20 || psram > 168) {
        printf("player: clocks %u/%u/%u MHz asked: not taken\n", cpu, psram, flash);
        return;
    }
    const unsigned vreg = cpu >= 504 ? VREG_VOLTAGE_1_65 : cpu >= 378 ? VREG_VOLTAGE_1_50 : VREG_VOLTAGE_1_10;
    int rxdelay = -1;   /* the rule, but the board's tuned one at its own clocks */
#ifdef FRANK_FLASH_RXDELAY
    if (cpu == FRANK_CPU_MHZ && flash == FRANK_FLASH_MHZ) rxdelay = FRANK_FLASH_RXDELAY;
#endif
    if (!frank_clocks_apply(cpu, vreg, flash, rxdelay)) printf("player: %u MHz cannot be made\n", cpu);
    frank_psram_retime(psram);
    frank_console_reclock();
    printf("player: clk_sys %u MHz, PSRAM up to %u MHz, flash up to %u MHz\n", cpu, psram, flash);
}

/* frank-dev launched this firmware: its launcher's reset vector is in sector
 * 0 instead of ours (frank/launch.h), which lies beyond this image */
static bool launched(void) {
    const uint32_t reset = ((const uint32_t *)XIP_BASE)[1];
    return reset < XIP_BASE || reset >= (uint32_t)&__flash_binary_end;
}

static void leave(void) {
    if (launched()) watchdog_hw->scratch[PLAYER_SCRATCH] = PLAYER_BACK;   /* the commander, no countdown */
    frank_reboot_clean(false);
}

/* a line at the bottom, then Enter (true) or Esc (false) */
static bool ask(const char *what) {
    term_attr(0x07);
    int x, y;
    term_where(&x, &y);
    if (x) term_putc('\n');
    term_attr(0x70);
    term_printf(" %s  Enter: run it again  Esc: %s ", what, launched() ? "frank-dev" : "restart");
    term_attr(0x07);
    term_show_cursor(false);
    kbd_flush();
    for (;;) {
        kbd_key_t k;
        sys_key(&k, -1);
        if (k.code == KEY_ENTER) return true;
        if (k.code == KEY_ESC) return false;
    }
}

/* 3 s of the USB host polled without pause before the program, the program's
 * name on the screen meanwhile. A Logitech Unifying receiver (046D:C534) on a
 * hub, at power-on, sends one report, drops off the bus and comes back; with
 * the program already running (its loop polls every 10 ms, its start does
 * not poll at all) TinyUSB did not enumerate it again, and the keyboard was
 * dead until the next power-on (one start in two). frank-dev's boot screens
 * poll that long anyway. Not cut short by a key: that first report is one. */
static void settle_usb(const char *name) {
    term_attr(0x08);
    term_clear();
    term_show_cursor(false);
    term_goto((vid_cols() - (int)strlen(name)) / 2, vid_rows() / 2);
    term_puts(name);
    term_attr(0x07);
    for (const uint32_t t0 = time_us_32(); time_us_32() - t0 < 3000000u;) {
        sys_poll();
        busy_wait_us_32(200);
    }
}

#if FRANK_PLAYER_LUA
/* the script and its modules (player.h), checked against the program's size */
#define MAX_CHUNKS 65
static lua_chunk_t chunks[MAX_CHUNKS];
static char module_files[MAX_CHUNKS][72];

static int read_chunks(const player_app_t *a) {
    const uint8_t *p = (const uint8_t *)(a + 1), *end = p + a->size;
    if (end - p < 4) return 0;
    uint32_t n;
    memcpy(&n, p, 4);
    p += 4;
    if (n < 1 || n > MAX_CHUNKS) return 0;
    for (uint32_t k = 0; k < n; k++) {
        player_lua_entry_t e;
        if (end - p < (ptrdiff_t)sizeof e) return 0;
        memcpy(&e, p, sizeof e);
        p += sizeof e;
        if (!e.name_len || PLAYER_PAD4(e.name_len) + (uint64_t)PLAYER_PAD4(e.size) > (uint64_t)(end - p)) return 0;
        lua_chunk_t *c = &chunks[k];
        c->name = (const char *)p;
        if (c->name[e.name_len - 1]) return 0;
        c->text = (const char *)p + PLAYER_PAD4(e.name_len);
        c->size = e.size;
        if (k == 0) {
            c->file = c->name;
        } else {                     /* "game.board" -> "game/board.lua", for messages */
            char *f = module_files[k];
            snprintf(f, sizeof module_files[k], "%s.lua", c->name);
            for (char *q = f; *q && strcmp(q, ".lua"); q++)
                if (*q == '.') *q = '/';
            c->file = f;
        }
        p += PLAYER_PAD4(e.name_len) + PLAYER_PAD4(e.size);
    }
    return (int)n;
}
#endif

int main(void) {
    frank_init(FW_NAME, FW_VERSION);
    apply_clocks();
    bench_init();
    frank_crumb(STAGE_BOOT, 0);
    vid_init(VID_640x480);
    kbd_init();
    frank_launch_core1(vid_core1_main);
    const FRESULT sd = frank_sd_mount();
    config_load();                      /* frank-dev's settings: the screen, the font, the sound */
    if (cfg.res == 800) vid_set_res(VID_800x600);
    vid_set_font(cfg.font);
    kbd_set_switch(cfg.kbd_switch);
    clock_init();
    sys_init();
    guard_init();
    audio_init();
    net_init();
    kbd_set_hotkey(setup_open);         /* Win+F12, as in frank-dev */
    frank_watchdog_start(4000);
    frank_boot_ok();
    if (sd != FR_OK) printf("SD: not mounted (%d)\n", sd);

    const char *why = NULL;
    const player_app_t *app = find_app(&why);
    if (!app) {
        term_clear();
        term_printf("frank-dev %s player %s\n\n%s\n", KIND == PLAYER_KIND_LUA ? "Lua" : "C", FW_VERSION, why);
        printf("player: %s\n", why);
        while (ask("No program.")) {}
        leave();
    }

#if FRANK_PLAYER_LUA
    const int n = read_chunks(app);
    if (!n) {
        term_clear();
        term_printf("frank-dev Lua player %s\n\nThe program in the flash is damaged: make the UF2 again.\n", FW_VERSION);
        while (ask("No program.")) {}
        leave();
    }
#else
    /* the name TinyCC opens, the program's argv[0] */
    static char file[48];
    snprintf(file, sizeof file, "app:/%.31s.elf", app->name);
    cc_set_memfile(file, app + 1, app->size);
#endif
    char dir[FSX_PATH];
    snprintf(dir, sizeof dir, "%s", app->dir);
    if (sd != FR_OK || !fsx_exists(dir)) strcpy(dir, "/");
    printf("player: %s, %lu bytes, in %s\n", app->name, (unsigned long)app->size, dir);

    settle_usb(app->name);
    for (;;) {
        term_attr(0x07);
        term_clear();
        term_show_cursor(true);
#if FRANK_PLAYER_LUA
        const int r = lua_run_chunks(dir, chunks, n);
        char m[64];
        if (r == 1 && lua_last_error()[0]) snprintf(m, sizeof m, "%s stopped on an error.", app->name);
#else
        char *argv[] = {file, NULL};
        const int r = cc_run(dir, 1, argv);
        char m[64];
        if (!cc_program_started()) snprintf(m, sizeof m, "%s could not be loaded.", app->name);
#endif
        else if (r == -1) snprintf(m, sizeof m, "%s stopped.", app->name);
        else snprintf(m, sizeof m, "%s ended: %d.", app->name, r);
        printf("player: %s\n", m);
        if (!ask(m)) leave();
    }
}
