#!/usr/bin/env python3
"""frank-dev — a program as a firmware, on a PC: what the board's `uf2`
command writes (src/player/uf2.c), from the player's image and a program.

    mkuf2.py PLAYER.bin PROGRAM OUT.uf2 [NAME [DIR]]

PLAYER.bin: build-<board>/player/player-c.bin or player-lua.bin
(tools/mkplayer.py), the one the program's kind wants.
PROGRAM: the object TinyCC or tools/fkcc made (.elf, .o: the C player's), or
a UF2 the board made, whose program (C, or a Lua script with its modules) is
taken out and put after this player (a program moved onto a newer player). NAME: the program's name (the file's, else);
DIR: the directory its files are in (the UF2's, else "/").
SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import struct
import sys
import zlib

MAGIC, VERSION = 0x50414B46, 1
KIND_C, KIND_LUA = 0, 1
FLASH = 0x10000000
FAMILY_ABS, FAMILY_ARM_S = 0xE48BFF57, 0xE48BFF59


def app_offset(n):
    return (n + 4095) & ~4095


def read_uf2(path):
    data = open(path, "rb").read()
    image = {}
    for i in range(len(data) // 512):
        b = data[i * 512:(i + 1) * 512]
        m0, m1, flags, addr, size, _, _, family = struct.unpack("<8I", b[:32])
        if m0 == 0x0A324655 and m1 == 0x9E5D5157 and family == FAMILY_ARM_S:
            image[addr] = b[32:32 + size]
    return image


def program_from_uf2(path):
    """the header and the object after the player in a board-made UF2"""
    image = read_uf2(path)
    for addr in sorted(image):
        if addr % 4096 == 0 and addr > FLASH and struct.unpack("<I", image[addr][:4])[0] == MAGIC:
            magic, ver, size, crc = struct.unpack("<4I", image[addr][:16])
            name = image[addr][16:48].split(b"\0")[0].decode()
            dir_ = image[addr][48:240].split(b"\0")[0].decode()
            kind = struct.unpack("<I", image[addr][240:244])[0]
            obj = b"".join(image[addr + 256 + i] for i in range(0, size, 256))[:size]
            if zlib.crc32(obj) != crc:
                sys.exit(f"mkuf2: {path}: the program's CRC does not match")
            return obj, name, dir_, kind
    sys.exit(f"mkuf2: {path}: no program in it (not made by frank-dev's uf2)")


def block(flags, addr, no, total, family, payload, fill=0xFF):
    data = payload.ljust(256, bytes([fill]))
    return struct.pack("<8I", 0x0A324655, 0x9E5D5157, flags, addr, 256, no, total, family) + \
        data.ljust(476, b"\0") + struct.pack("<I", 0x0AB16F30)


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    player = open(sys.argv[1], "rb").read()
    src, out = sys.argv[2], sys.argv[3]
    if src.lower().endswith(".uf2"):
        obj, name, dir_, kind = program_from_uf2(src)
    else:
        obj, name, dir_, kind = open(src, "rb").read(), os.path.splitext(os.path.basename(src))[0], "/", KIND_C
    if len(sys.argv) > 4:
        name = sys.argv[4]
    if len(sys.argv) > 5:
        dir_ = sys.argv[5]
    if kind == KIND_C and obj[:4] != b"\x7fELF":
        sys.exit(f"mkuf2: {src}: not an ELF object")
    hdr = struct.pack("<4I", MAGIC, VERSION, len(obj), zlib.crc32(obj)) + \
        name.encode()[:31].ljust(32, b"\0") + dir_.encode()[:191].ljust(192, b"\0") + struct.pack("<I", kind) + bytes(12)
    at = app_offset(len(player))
    image = player.ljust(at, b"\xff") + hdr + obj
    if FLASH + len(image) > 0x10E00000 - 4096:
        sys.exit("mkuf2: too big to launch beside frank-dev")
    n = (len(image) + 255) // 256
    # RP2350-E10: picotool's absolute block first, as it has it
    absb = bytearray(block(0x2000 | 0x8000, 0x10FFFF00, 0, 2, FAMILY_ABS, b"", 0xEF))
    absb[32 + 256:32 + 260] = bytes([0x04, 0xE3, 0x57, 0x99])
    with open(out, "wb") as f:
        f.write(absb)
        for i in range(n):
            f.write(block(0x2000, FLASH + i * 256, i, n, FAMILY_ARM_S, image[i * 256:(i + 1) * 256]))
    print(f"mkuf2: {out}: {name} ({'Lua' if kind == KIND_LUA else 'C'}), {len(obj)} bytes after a "
          f"{len(player) // 1024} KB player, in {dir_}")


main()
