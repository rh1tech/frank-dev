/*
 * frank-dev — the wall clock (see clock.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "clock.h"

#include "board.h"
#include "ff.h"
#ifndef FRANK_HOST
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#endif
#include "pico/stdlib.h"

static frank_rtc_t rtc;
static frank_rtc_time_t now;
static bool valid;
static uint32_t last_us;

#ifdef FRANK_HOST
#include <time.h>
/* the desktop build: the computer's clock */
void clock_init(void) { last_us = 0; }
void clock_tick(void) {
    const time_t t = time(NULL);
    const struct tm *l = localtime(&t);
    now.year = (uint16_t)(l->tm_year + 1900), now.mon = (uint8_t)(l->tm_mon + 1), now.day = (uint8_t)l->tm_mday;
    now.hour = (uint8_t)l->tm_hour, now.min = (uint8_t)l->tm_min, now.sec = (uint8_t)l->tm_sec;
    valid = true;
}
#else
/* the fallback bus (board.h) */
#define BUS (FRANKDEV_RTC_I2C_INST ? i2c1 : i2c0)
static bool bus_read(void *ctx, uint8_t addr7, uint8_t reg, uint8_t *buf, size_t n) {
    (void)ctx;
    if (i2c_write_timeout_us(BUS, addr7, &reg, 1, true, 2000) != 1) return false;
    return i2c_read_timeout_us(BUS, addr7, buf, n, false, 2000 + 200 * (uint32_t)n) == (int)n;
}
static bool bus_write(void *ctx, uint8_t addr7, const uint8_t *buf, size_t n) {
    (void)ctx;
    return i2c_write_timeout_us(BUS, addr7, buf, n, false, 2000 + 200 * (uint32_t)n) == (int)n;
}

void clock_init(void) {
    if (frank_rtc_init_board(&rtc) == FRANK_RTC_NONE) {
        i2c_init(BUS, 100 * 1000);
        gpio_set_function(FRANKDEV_RTC_I2C_SDA, GPIO_FUNC_I2C);
        gpio_set_function(FRANKDEV_RTC_I2C_SCL, GPIO_FUNC_I2C);
        gpio_pull_up(FRANKDEV_RTC_I2C_SDA);
        gpio_pull_up(FRANKDEV_RTC_I2C_SCL);
        if (frank_rtc_attach(&rtc, bus_read, bus_write, NULL) == FRANK_RTC_NONE) {
            /* nothing answers: give the pins back */
            gpio_set_function(FRANKDEV_RTC_I2C_SDA, GPIO_FUNC_NULL);
            gpio_set_function(FRANKDEV_RTC_I2C_SCL, GPIO_FUNC_NULL);
            return;
        }
    }
    bool lost = true;
    valid = frank_rtc_read(&rtc, &now, &lost) && !lost && frank_rtc_time_valid(&now);
    last_us = time_us_32();
}

void clock_tick(void) {
    if (rtc.chip == FRANK_RTC_NONE) return;
    const uint32_t t = time_us_32();
    if (t - last_us < 1000000u) return;
    last_us = t;
    bool lost = true;
    frank_rtc_time_t n;
    if (frank_rtc_read(&rtc, &n, &lost)) {
        now = n;
        valid = !lost && frank_rtc_time_valid(&n);
    }
}

#endif

bool clock_now(frank_rtc_time_t *t) {
    *t = now;
    return valid;
}

bool clock_set(const frank_rtc_time_t *t) {
    if (rtc.chip == FRANK_RTC_NONE || !frank_rtc_set(&rtc, t)) return false;
    now = *t;
    valid = true;
    return true;
}

const char *clock_chip(void) { return frank_rtc_chip_name(rtc.chip); }

/* FatFs: the time for new and changed files (frank_storage.c's is weak) */
DWORD get_fattime(void) {
    if (!valid) return (DWORD)(2026 - 1980) << 25 | 1u << 21 | 1u << 16;
    return (DWORD)(now.year - 1980) << 25 | (DWORD)now.mon << 21 | (DWORD)now.day << 16 |
           (DWORD)now.hour << 11 | (DWORD)now.min << 5 | (DWORD)(now.sec / 2);
}
