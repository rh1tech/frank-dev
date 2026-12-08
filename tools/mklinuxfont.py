#!/usr/bin/env python3
"""tools/mklinuxfont.py: frank-linux's console font as a frank-dev cell font.

  tools/mklinuxfont.py [FRANK_LINUX_DIR]     -> src/video/font_vga.h

frank-linux's terminal draws the IBM VGA 8x16 sheet for ASCII and Terminus
Bold (ter-u16b, Unifont where Terminus has nothing) above it
(frank-linux/firmware/master-ioserver/term: font_vga.h, font_unicode.c, made
by its tools/genfont.py). This takes those glyphs, crisp (coverage 0 or 15),
for the very code points of src/video/font.h and in its order, so a screen's
cells mean the same in either font and switching is a copy. A code point the
frank-linux font lacks comes from the VGA sheet's code page 437 symbols, or
from font.h, made bold and crisp like Terminus Bold.

Two passes over frank-linux's glyphs make them fit an 8-pixel cell:

- its sheet's mistakes put right: Y's arms (0x67, a pixel into the next
  cell), and code page 437's 0x0B-0x0F, which the sheet has as control-code
  pictures ("VT", "FF", "CR", "SO", "SI") instead of the symbols, taken from
  the IBM VGA ROM (FIXES below);
- column 7 kept empty, as the VGA's ninth column was blank: a glyph with ink
  there touched the next one (Terminus Bold's 8-wide letters, Unifont's
  right-leaning ones, font.h's made a pixel wider). One that leaves column 0
  empty moves a pixel left; one that uses both edges loses the column that
  costs least (see narrow()). Box drawing, blocks, the underscore and the
  like are meant to join their neighbours and are left alone (joins()).

SPDX-License-Identifier: GPL-3.0-or-later"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FD = os.path.join(HERE, "..")
FL = sys.argv[1] if len(sys.argv) > 1 else os.path.join(FD, "..", "frank-linux")
TERM = os.path.join(FL, "firmware", "master-ioserver", "term")


def nums(text):
    return [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]+)", text)]


# frank-dev's glyph list and its own bits (the fallback)
fh = open(os.path.join(FD, "src", "video", "font.h")).read()
n = int(re.search(r"#define FONT_GLYPHS (\d+)", fh).group(1))
bits_src = fh[fh.index("font_terminus_bits"):]
bits_src = bits_src[bits_src.index("{") + 1:bits_src.index("};")]
own = nums(bits_src)
assert len(own) == n * 16, (len(own), n)
cp_src = fh[fh.index("font_cp["):]
cp_src = cp_src[cp_src.index("{") + 1:cp_src.index("};")]
cps = [int(x, 0) for x in re.findall(r"0x[0-9A-Fa-f]+|\d+", cp_src)]
assert len(cps) == n

# the VGA sheet: 512x64 pixels stored bottom-up, 64 glyphs across (font.c font_init)
vga_bytes = nums(open(os.path.join(TERM, "font_vga.h")).read().split("{", 1)[1])
assert len(vga_bytes) >= 4096
vga = [[0] * 16 for _ in range(256)]
for br in range(64):
    for bc in range(64):
        cr = (63 - br) % 16
        cn = ((63 - br) // 16) * 64 + bc
        vga[cn][cr] = vga_bytes[br * 64 + bc]

# the Unicode glyphs, each line "{ 16 bytes }, /* U+XXXX source */"
uni = {}
for m in re.finditer(r"\{([^}]*)\},\s*/\*\s*U\+([0-9A-Fa-f]+)\s+(\w+)", open(os.path.join(TERM, "font_unicode.c")).read()):
    uni[int(m.group(2), 16)] = nums(m.group(1))


# the VGA sheet's other glyphs by their Unicode code points (code page 437)
CP437 = ("\u0000☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼"
         " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~⌂"
         "ÇüéâäàåçêëèïîìÄÅÉæÆôöòûùÿÖÜ¢£¥₧ƒáíóúñÑªº¿⌐¬½¼¡«»░▒▓│┤╡╢╖╕╣║╗╝╜╛┐└┴┬├─┼╞╟╚╔╩╦╠═╬╧╨╤╥╙╘╒╓╫╪┘┌█▄▌▐▀"
         "αßΓπΣσµτΦΘΩδ∞φε∩≡±≥≤⌠⌡÷≈°∙·√ⁿ²■\u00a0")
cp437 = {ord(ch): i for i, ch in enumerate(CP437) if i >= 1}


# the VGA ROM's glyphs where frank-linux's sheet is wrong (8 pixels a row, MSB left)
FIXES = {
    ord("Y"): [0x00, 0x00, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x18, 0x18, 0x18, 0x18, 0x3C, 0x00, 0x00, 0x00, 0x00],
    0x2642: [0x00, 0x00, 0x1E, 0x0E, 0x1A, 0x32, 0x78, 0xCC, 0xCC, 0xCC, 0xCC, 0x78, 0x00, 0x00, 0x00, 0x00],  # ♂
    0x2640: [0x00, 0x00, 0x3C, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x18, 0x7E, 0x18, 0x18, 0x00, 0x00, 0x00, 0x00],  # ♀
    0x266A: [0x00, 0x00, 0x3F, 0x33, 0x3F, 0x30, 0x30, 0x30, 0x30, 0x70, 0xF0, 0xE0, 0x00, 0x00, 0x00, 0x00],  # ♪
    0x266B: [0x00, 0x00, 0x7F, 0x63, 0x7F, 0x63, 0x63, 0x63, 0x63, 0x67, 0xE7, 0xE6, 0xC0, 0x00, 0x00, 0x00],  # ♫
    0x263C: [0x00, 0x00, 0x00, 0x18, 0x18, 0xDB, 0x3C, 0xE7, 0x3C, 0xDB, 0x18, 0x18, 0x00, 0x00, 0x00, 0x00],  # ☼
}


def joins(cp):
    """glyphs meant to reach the cell's edges and join the next one"""
    return (0x2500 <= cp <= 0x259F            # box drawing, blocks, shades
            or cp in (0x5F, 0x2014, 0x2015, 0x203E, 0x23AF)   # _ — ― ‾ ⎯
            or 0x23BA <= cp <= 0x23BD         # horizontal scan lines
            or 0x25D8 <= cp <= 0x25DB         # inverse bullet and circles, whole cells
            or 0x25E2 <= cp <= 0x25E5)        # the corner triangles


def ink(row, x):
    return (row >> (4 * x)) & 15


def narrow(rows):
    """an 8-wide glyph 7 wide: the column whose loss costs least goes, the
    right part moves a pixel left. A column costs a row where it differs from
    both neighbours (an isolated dot, or the only gap between two strokes)
    and, less, one where it is half of a 2-pixel run (a bold stem thinned);
    of the cheapest, the one nearest the middle."""
    def cost(c):
        bad = thin = 0
        for r in rows:
            p, l, rt = ink(r, c) > 0, ink(r, c - 1) > 0, ink(r, c + 1) > 0
            if p != l and p != rt:
                bad += 1
            elif p:
                a = c
                while a > 0 and ink(r, a - 1):
                    a -= 1
                b = c
                while b < 7 and ink(r, b + 1):
                    b += 1
                if b - a + 1 == 2:
                    thin += 1
        return bad * 16 + thin * 4 + abs(c - 3.5)
    c = min(range(1, 7), key=cost)
    out = []
    for r in rows:
        lo = r & ((1 << (4 * c)) - 1)
        hi = r >> (4 * (c + 1))
        out.append(lo | (hi << (4 * c)))
    return out


def fit(cp, rows):
    """column 7 empty, unless the glyph joins its neighbours"""
    if joins(cp) or not any(ink(r, 7) for r in rows):
        return rows
    if not any(ink(r, 0) for r in rows):
        return [r >> 4 for r in rows]       # a pixel left
    return narrow(rows)


def bold_crisp(words16):
    """a glyph of font.h's (Terminus normal, anti-aliased) made like ter-u16b:
    crisp, and a pixel wider to the right, as Terminus's own bold is"""
    out = []
    for w in words16:
        on = [((w >> (4 * k)) & 15) >= 8 for k in range(8)]
        b = 0
        for k in range(8):
            if on[k] or (k > 0 and on[k - 1]):
                b |= 15 << (4 * k)
        out.append(b)
    return out


def cell_rows(rows8):
    """8 pixels a row, MSB leftmost -> a word, left pixel in the low nibble, 15 or 0"""
    out = []
    for b in rows8:
        w = 0
        for k in range(8):
            if b & (0x80 >> k):
                w |= 15 << (4 * k)
        out.append(w)
    return out


words, taken = [], {"vga": 0, "frank-linux": 0, "cp437": 0, "kept": 0, "fixed": 0}
for g, cp in enumerate(cps):
    if cp in FIXES:
        words += cell_rows(FIXES[cp])
        taken["fixed"] += 1
    elif 32 <= cp < 127:
        words += cell_rows(vga[cp])
        taken["vga"] += 1
    elif cp in uni:
        words += cell_rows(uni[cp])
        taken["frank-linux"] += 1
    elif cp in cp437:
        words += cell_rows(vga[cp437[cp]])
        taken["cp437"] += 1
    elif 0x2000 <= cp <= 0x200F or cp == 0x205F:
        words += own[g * 16:(g + 1) * 16]      # spaces
        taken["kept"] += 1
    else:
        words += bold_crisp(own[g * 16:(g + 1) * 16])
        taken["kept"] += 1

moved = narrowed = 0
for g, cp in enumerate(cps):
    rows = words[g * 16:(g + 1) * 16]
    new = fit(cp, rows)
    if new != rows:
        if any(ink(r, 0) for r in rows):
            narrowed += 1
        else:
            moved += 1
        words[g * 16:(g + 1) * 16] = new
taken["moved left"], taken["narrowed"] = moved, narrowed

out = os.path.join(FD, "src", "video", "font_vga.h")
with open(out, "w") as f:
    f.write("/* GENERATED by tools/mklinuxfont.py from frank-linux's console font: the IBM VGA\n"
            " * 8x16 sheet for ASCII, Terminus Bold (ter-u16b, SIL OFL 1.1) and GNU Unifont\n"
            " * (GPL-2.0-or-later with the font embedding exception) above it. Do not edit.\n"
            f" * {taken['vga']} glyphs from the VGA sheet, {taken['frank-linux']} from its Unicode sheet, {taken['cp437']}\n"
            f" * from the VGA sheet's code page 437 symbols, {taken['kept']} from font.h, made bold and crisp,\n"
            f" * {taken['fixed']} from the VGA ROM where the sheet is wrong; column 7 kept empty: {taken['moved left']}\n"
            f" * moved a pixel left, {taken['narrowed']} narrowed. The glyphs and their order are font.h's. */\n")
    f.write(f"static const uint32_t font_vga_bits[{n} * 16] __attribute__((aligned(4))) = {{\n")
    for i in range(0, len(words), 8):
        f.write("    " + ", ".join(f"0x{w:08X}" for w in words[i:i + 8]) + ",\n")
    f.write("};\n")
print(f"{out}: {n} glyphs: {taken}")
