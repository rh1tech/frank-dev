/*
 * frank-dev — the board for programs (see dev.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

/* the program ended: its pins go back to inputs, its I2C and SPI are closed */
void dev_prog_end(void);
/* and the tape input closed (tape.c) */
void tape_prog_end(void);
