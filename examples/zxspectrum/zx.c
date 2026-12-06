/*
 * ZX Spectrum 48K, the whole program in one file for TinyCC on the board:
 * open it in the IDE (edit zx.c) and press Ctrl+F9, or "run zx.c [game.tap]"
 * on the command line. Unoptimised, so slower than the gcc build (build.sh).
 *
 * No ZXSPECTRUM here: it selects Z80.c's opcode fetch through a global held
 * in r9, which TinyCC cannot do. Without it the core fetches through RdZ80
 * (main.c), the same memory map with the same tape trap.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define EXECZ80 1
#define LSB_FIRST 1
#include "main.c"
#include "Z80.c"
