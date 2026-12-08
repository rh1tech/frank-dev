/*
 * frank-dev — a program as a firmware of its own: a player (player.c), a
 * small firmware with frank-dev's run time, and the program after it in the
 * flash, in the UF2 that frank-dev writes (uf2.c). Two players: the C one
 * (TinyCC as the loader) and the Lua one (Lua 5.4, no TinyCC).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 *   0x10000000                the player (built with frank-dev, kept in its
 *                             flash: player_blob)
 *   the next 4 KB boundary    player_app_t, then the program:
 *                             C: the object TinyCC makes (tcc -o x.elf, the
 *                             .elf run takes), linked against the player's
 *                             exports at every start, as frank-dev's run does;
 *                             Lua: the script and the modules it requires
 *                             (player_lua_entry_t each, the script first)
 */
#pragma once

#include <stdint.h>

#define PLAYER_APP_MAGIC 0x50414B46u   /* "FKAP" */
#define PLAYER_APP_VERSION 1

typedef struct {
    uint32_t magic;          /* PLAYER_APP_MAGIC */
    uint32_t version;        /* PLAYER_APP_VERSION */
    uint32_t size;           /* the object's bytes, right after this header */
    uint32_t crc;            /* CRC-32 of the object */
    char name[32];           /* the program's name: "tetris" */
    char dir[192];           /* the directory it was made in, its files' (fsx: "/games", "1:/x") */
    uint32_t kind;           /* PLAYER_KIND_C or PLAYER_KIND_LUA */
    /* the clocks the firmware runs at, MHz (0: the board's own, as the
     * player was built): set by the player before the screen and the rest
     * start (UF2s made before these were zero there) */
    uint32_t cpu_mhz, psram_mhz, flash_mhz;
} player_app_t;              /* 256 bytes */

#define PLAYER_KIND_C 0
#define PLAYER_KIND_LUA 1

/* A Lua program: after the header a uint32_t count, then count entries, each
 * this, its name (NUL-terminated) and its text, both padded to 4 bytes. The
 * first is the script ("tetris.lua"), the rest modules by the name require
 * takes ("ui", "game.board"). */
typedef struct {
    uint32_t name_len;       /* with its NUL */
    uint32_t size;           /* the text's bytes */
} player_lua_entry_t;
#define PLAYER_PAD4(n) (((n) + 3u) & ~3u)

_Static_assert(sizeof(player_app_t) == 256, "player_app_t is one UF2 block");

/* The program's object begins at this flash offset after an image of `bytes` */
#define PLAYER_APP_OFFSET(bytes) (((bytes) + 4095u) & ~4095u)

/* watchdog scratch 2, which the launcher (frank/launch.h) reads only for its
 * own GO: the player asks frank-dev for its commander instead of the countdown */
#define PLAYER_SCRATCH 2
#define PLAYER_BACK 0x4241434Bu        /* "BACK" */

/* CRC-32 (IEEE), bytewise */
static inline uint32_t player_crc32(uint32_t crc, const void *p, uint32_t n) {
    const uint8_t *b = p;
    crc = ~crc;
    while (n--) {
        crc ^= *b++;
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
