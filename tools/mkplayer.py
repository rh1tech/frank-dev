#!/usr/bin/env python3
"""frank-dev — a player's flash image for frank-dev to carry (src/player).

    mkplayer.py OBJCOPY NM player.elf player.bin

Writes player.bin, and player.bin.z for frank-dev's flash: its size and its
CRC-32 (4 bytes each, little-endian), then the image deflated (raw deflate,
no zlib header), which src/player/inflate.c undoes when the board writes a
UF2 (deflate has no check of its own: the CRC is it).

The image from 0x10000000 to __flash_binary_end, which is where the player
looks for the program (src/player/player.h, PLAYER_APP_OFFSET): the .bin must
end exactly there, or the program would land where the player does not look.
SPDX-License-Identifier: GPL-3.0-or-later
"""
import struct
import subprocess
import sys
import zlib

objcopy, nm, elf, out = sys.argv[1:5]
subprocess.run([objcopy, "-O", "binary", elf, out], check=True)
syms = subprocess.run([nm, elf], check=True, capture_output=True, text=True).stdout
end = next(int(l.split()[0], 16) for l in syms.splitlines() if l.endswith(" __flash_binary_end"))
data = open(out, "rb").read()
want = end - 0x10000000
if len(data) > want:
    sys.exit(f"mkplayer: {out} is {len(data)} bytes, past __flash_binary_end ({want}): a section outside the flash image")
if len(data) < want:
    data += b"\xff" * (want - len(data))
    open(out, "wb").write(data)
c = zlib.compressobj(9, zlib.DEFLATED, -15)
z = c.compress(data) + c.flush()
open(out + ".z", "wb").write(struct.pack("<II", len(data), zlib.crc32(data)) + z)
print(f"mkplayer: {out}: {len(data) // 1024} KB, {len(z) // 1024} KB deflated")
