/*
 * frank-dev — threads for programs (see thread.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

/* the places a thread may give way: the program's waits (fk_yield,
 * fk_sleep_ms, fk_gfx_vsync, fk_key_wait: at once) and fk_key_get (after
 * its turn of 10 ms), never inside a library call's work */
void thread_tick(void);         /* after its turn of 10 ms */
void thread_yield(void);        /* now */
void thread_prog_end(void);
