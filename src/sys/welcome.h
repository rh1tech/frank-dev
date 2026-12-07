/*
 * frank-dev — the welcome: two screens in the manner of an old AMIBIOS. The
 * first is the power-on self test: the logo, the firmware and the board,
 * then a line for every part that comes up, as it does. The second is the
 * system configuration table. A key skips either.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

/* the first screen's head: the logo, the version, the board */
void welcome_begin(void);
/* one line of the self test, shown at once */
void welcome_line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* the end of the first screen, a pause, the second screen, a pause */
void welcome_end(void);
/* A firmware launched before (frank/launch.h, settings [boot] start): a
 * dialog over the first screen counting down 4 seconds, then the firmware.
 * A key stops it: frank-dev goes on, and the firmware is not started at boot
 * any more (until it is launched again). Returns only when stopped. */
void welcome_launch(void);
