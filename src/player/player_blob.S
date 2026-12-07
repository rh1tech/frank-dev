/*
 * frank-dev — the players' flash images (tools/mkplayer.py: the size, the
 * CRC-32, then the image deflated), carried in frank-dev's flash for uf2.c
 * to write out.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
    .section .rodata.player_blob, "a"

    .balign 4
    .global player_c_z
player_c_z:
    .incbin PLAYER_C_Z
player_c_z_end:
    .balign 4
    .global player_c_z_size
player_c_z_size:
    .word player_c_z_end - player_c_z

    .balign 4
    .global player_lua_z
player_lua_z:
    .incbin PLAYER_LUA_Z
player_lua_z_end:
    .balign 4
    .global player_lua_z_size
player_lua_z_size:
    .word player_lua_z_end - player_lua_z
