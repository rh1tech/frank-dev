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
 * The bench's console commands are in src/sys/bench.c.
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
#include "sys/bench.h"
#include "sys/clock.h"
#include "sys/settings.h"
#include "sys/sys.h"
#include "sys/welcome.h"
#include "term/term.h"
#include "ui/setup.h"
#include "util/text.h"
#include "video/vid.h"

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
    bench_init();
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
#if FRANKDEV_VIDEO_VGA
    welcome_line("Sound .. %s (VGA has none)", audio_output_name());
#else
    if (!strcmp(audio_output_name(), "HDMI only")) welcome_line("Sound .. HDMI only");
    else welcome_line("Sound .. HDMI and %s", audio_output_name());
#endif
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
