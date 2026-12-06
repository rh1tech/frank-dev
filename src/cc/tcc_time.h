/*
 * frank-dev — time for TinyCC (-bench, __DATE__ and __TIME__).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef FRANKDEV_TCC_TIME_H
#define FRANKDEV_TCC_TIME_H

#include <time.h>

unsigned tcc_clock_ms(void);
/* 0 and *value set: the wall clock's time (local time, read with gmtime);
 * -1: no clock */
int tcc_timestamp(time_t *value);

#endif
