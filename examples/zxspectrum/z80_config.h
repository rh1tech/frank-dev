/*
 * ZX Spectrum for frank-dev: z80-core's options (Z80_CONFIG_H; the assembler reads it too)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef ZX_Z80_CONFIG_H
#define ZX_Z80_CONFIG_H

/* 1 KB pages, main.c's: one of the ROM's is a hole, for the tape trap in it.
 * The ROM has no pages for writing. */
#define Z80_PAGE_SHIFT  10
#define Z80_PAGE_HOLES  1
#define Z80_PAGE_TABLE  zx_rpage
#define Z80_READ_TABLE  zx_rpage
#define Z80_WRITE_TABLE zx_wpage
#define Z80_READ        zx_read
#define Z80_WRITE       zx_write
#define Z80_IN          zx_in
#define Z80_OUT         zx_out

#endif
