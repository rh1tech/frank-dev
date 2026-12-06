/*
 * frank-dev — the system loop: what every wait on core 0 must keep doing
 * (watchdog, crumb, console, keyboard), and the blocking key read that every
 * modal screen uses.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "kbd/kbd.h"

/* crumb stages: where core 0 is, for safe mode after a hang */
enum {
    STAGE_BOOT = 1,
    STAGE_IDLE = 2,      /* waiting for a key */
    STAGE_FILEOP = 3,    /* copying, deleting */
    STAGE_VIEW = 4,
    STAGE_SHELL = 5,
};

void sys_init(void);
/* One pass of housekeeping; cheap, call it from any loop that takes time. */
void sys_poll(void);
/* The next key; timeout_ms < 0 waits for ever. False on timeout. */
bool sys_key(kbd_key_t *k, int timeout_ms);
/* A key is waiting (keyboard or console) */
bool sys_key_ready(void);

/* Called from sys_poll() about 4 times a second while keys are awaited
 * (a clock, a status line); NULL for none. */
void sys_set_idle(void (*fn)(void));
void (*sys_get_idle(void))(void);
/* Called after the resolution changed (the screen must be drawn again). */
void sys_set_redraw(void (*fn)(void));
/* Change the resolution from anywhere (applied in sys_poll on core 0) */
void sys_request_res(int res);
