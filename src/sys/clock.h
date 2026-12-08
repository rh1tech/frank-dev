/*
 * frank-dev — the wall clock: the board's RTC (DS3231 on the FRANK PGA) read
 * once a second; file times come from it (FatFs get_fattime).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>

#include "frank/rtc.h"

void clock_init(void);
/* from sys_poll(): reads the chip once a second */
void clock_tick(void);
/* false: no clock on this board, or its time was lost (a flat coin cell) */
bool clock_now(frank_rtc_time_t *t);
bool clock_set(const frank_rtc_time_t *t);
bool clock_set_utc(long long local_secs);   /* seconds since 1970 (in local time) */
const char *clock_chip(void);
