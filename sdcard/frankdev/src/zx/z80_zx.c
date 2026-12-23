/* ZX Spectrum for frank-dev: z80-core's interrupts, and with ZX_Z80_C its C
 * interpreter (zx.c) in place of the assembly one (z80_zx.S)
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef Z80_CONFIG_H
#define Z80_CONFIG_H "z80_config.h"
#endif
#include "z80_core.c"
#ifdef ZX_Z80_C
#include "z80_run.c"
#endif
