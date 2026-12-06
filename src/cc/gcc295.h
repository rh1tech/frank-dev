/*
 * frank-dev — the gcc command: gcc 2.95.3 on the board (see gcc295.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

/* gcc 2.95.3's cc1 on the card (tools/gcc295/build.sh makes it) */
#define GCC295_CC1 "/frankdev/gcc/cc1.elf"

/* gcc's command line, argv[0] "gcc"; 0 on success */
int cc_gcc(const char *cwd, int argc, char **argv);
