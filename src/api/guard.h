/*
 * frank-dev — the guard of a running program (see guard.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

void guard_init(void);
/* the program's code: where a tick may find it running */
void guard_add_code(const void *p, unsigned long n);
void guard_clear_code(void);
void guard_start(void);
void guard_stop(void);
extern volatile uint32_t guard_breaks, guard_ticks;
