/*
 * ZX Spectrum 48K, the whole program in one file for TinyCC on the board:
 * open it in the IDE (edit zx.c) and press Ctrl+F9, or "run zx.c [game.tap]"
 * on the command line. TinyCC has no assembler: this is z80-core's C interpreter,
 * unoptimised, so slower than zx.rsp, which links the assembly one (z80core.o).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define ZX_Z80_C 1
#include "main.c"
#include "z80_zx.c"
