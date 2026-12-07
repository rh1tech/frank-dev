/*
 * frank-dev — a program as a firmware: a player (player.h) and the program
 * written as a UF2, which frank-dev launches (run x.uf2) and picotool or the
 * BOOTSEL drive writes like any other. C programs get the C player, Lua
 * scripts the Lua one, with every module they require.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* this build carries the players (not the desktop build) */
bool uf2_player_available(void);
/* A player's size in the flash, in bytes (the C one, or the Lua one) */
uint32_t uf2_player_bytes(bool lua);

/* src (.c, .rsp, .elf, .o, .lua; a full path) into out (.uf2): a .c or a
 * project compiled and linked first (its messages on the screen, or captured
 * as the caller set it up), a .lua bundled with the modules it requires
 * (found next to it or in /frankdev/lua, as require finds them; "N modules:
 * a, b" into info), then the UF2 written with progress(done, total, ctx) now
 * and then. NULL when done, else what went wrong. */
const char *uf2_make(const char *src, const char *out, void (*progress)(uint32_t done, uint32_t total, void *ctx),
                     void *ctx, char *info, size_t infolen);
