/*
 * frank-dev — what p2c's Turbo Pascal calls that p2clib has not: Random,
 * Random(n) and Randomize (lang/pascal/p2crc names them).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <p2c/p2c.h>
#include <fk.h>
#include <stdlib.h>

/* Turbo's generator: RandSeed * 134775813 + 1 */
long RandSeed;
Anyptr ExitProc;

static unsigned long next(void) {
    RandSeed = (long)((unsigned long)RandSeed * 134775813ul + 1ul);
    return (unsigned long)RandSeed;
}

long _randint(long n) { return n > 0 ? (long)((unsigned long long)next() * (unsigned long)n >> 32) : 0; }
double _randreal(void) { return (double)next() / 4294967296.0; }
Void _randomize(void) { RandSeed = (long)fk_time_us(); }
