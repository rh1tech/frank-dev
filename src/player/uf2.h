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

/* What a firmware can be made for: this board (its players built in), and
 * every other board whose players are on the card, in UF2_PLAYERS_DIR (made
 * on a PC by tools/players.sh, listed in its players.txt): a board and a
 * video output each, as a firmware's pins and video are fixed when it is
 * built. The clocks are not: they go in the UF2 (player.h) and the player
 * sets them as it starts. */
#define UF2_PLAYERS_DIR "/frankdev/players"
typedef struct {
    char id[16];            /* "M1-vga": the players' file names; "" this board's own, built in */
    char board[4];          /* "M1" */
    char video[12];         /* "hdmi", "hdmi-pio", "vga" */
    char name[48];          /* the board: "Murmulator 1 pinout, Pico 2 (M1P2)" */
    char video_name[32];    /* "HDMI (PIO)", "HDMI, built in" */
    unsigned flash_kb;      /* how much a UF2 may fill */
    unsigned cpu_mhz, psram_mhz, flash_mhz;   /* the board's own clocks: its PSRAM's and flash's best */
} uf2_board_t;
/* this board first, then the card's; the number found */
int uf2_boards(uf2_board_t *out, int max);

typedef struct {
    char id[16];            /* uf2_board_t's ("" this board) */
    unsigned cpu_mhz, psram_mhz, flash_mhz;   /* 0: the board's own */
} uf2_target_t;

/* src (.c, .rsp, .elf, .o, .lua; a full path) into out (.uf2): a .c or a
 * project compiled and linked first (its messages on the screen, or captured
 * as the caller set it up), a .lua bundled with the modules it requires
 * (found next to it or in /frankdev/lua, as require finds them; "N modules:
 * a, b" into info), then the UF2 written with progress(done, total, ctx) now
 * and then. NULL when done, else what went wrong. */
/* for target (NULL: this board as it is) */
const char *uf2_make(const char *src, const char *out, const uf2_target_t *target,
                     void (*progress)(uint32_t done, uint32_t total, void *ctx), void *ctx, char *info, size_t infolen);
