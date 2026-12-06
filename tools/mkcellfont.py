#!/usr/bin/env python3
"""mkcellfont.py: a monospace TrueType font into the text mode's Unicode cell font.

  tools/mkcellfont.py FONT.ttf OUT.h [--size PX] [--wght W] [--gamma G] [--baseline ROW]

The cell is 8x16 pixels; each pixel is a 4-bit coverage (0 background .. 15
foreground), so the renderer draws anti-aliased text in a cell's two colours.
The glyphs cover the Latin, Greek and Cyrillic scripts and the usual symbols
(RANGES below), whatever of them the font has. Box drawing and block elements
are drawn here on the cell grid, not taken from the font, so frames join
exactly at the cell edges.

Output (C header):
  FONT_GLYPHS                 the number of glyphs; glyph 0 is the replacement (U+FFFD or '?')
  font_terminus_bits[FONT_GLYPHS * 16] glyph-major (flash; vid.c copies the font in use to SRAM), one 32-bit word per row, left pixel in the low nibble
  font_map[]                  {first, last, glyph}: sorted code point ranges -> first glyph
  font_cp[FONT_GLYPHS]        each glyph's code point (screen dumps)

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-3.0-or-later
"""
import argparse
import unicodedata

from PIL import Image, ImageDraw, ImageFont

W, H = 8, 16

RANGES = [
    (0x0020, 0x007E),   # ASCII
    (0x00A0, 0x024F),   # Latin-1, Latin Extended-A and -B
    (0x0250, 0x02FF),   # IPA, spacing modifiers (what the font has)
    (0x0370, 0x03FF),   # Greek
    (0x0400, 0x052F),   # Cyrillic and its supplement
    (0x1E00, 0x1EFF),   # Latin Extended Additional (Vietnamese)
    (0x2000, 0x206F),   # punctuation: dashes, quotes, bullet, ellipsis
    (0x20A0, 0x20BF),   # currency
    (0x2100, 0x214F),   # letterlike: No, TM
    (0x2190, 0x21FF),   # arrows
    (0x2200, 0x22FF),   # mathematical operators
    (0x2300, 0x23FF),   # technical
    (0x2500, 0x259F),   # box drawing, blocks (drawn on the grid)
    (0x25A0, 0x25FF),   # geometric shapes
    (0x2600, 0x26FF),   # symbols
    (0xFFFD, 0xFFFD),
]
# the PC's control pictures, wanted even where a font lacks some
EXTRA = [0x263A, 0x263B, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022, 0x25D8, 0x25CB, 0x25D9, 0x2642, 0x2640,
         0x266A, 0x266B, 0x263C, 0x25BA, 0x25C4, 0x2195, 0x203C, 0x00B6, 0x00A7, 0x25AC, 0x21A8, 0x2191,
         0x2193, 0x2192, 0x2190, 0x221F, 0x2194, 0x25B2, 0x25BC, 0x2302]

# ---- box drawing, on the cell grid ----
VX, HY = 3, 7            # single lines: the column and the row
DA, DB = 1, 5            # double vertical lines: columns
DC, DD = 5, 9            # double horizontal lines: rows


def box_parts(name):
    """{'U','D','L','R'} -> 1 single, 2 double, from the Unicode name (light and double only)."""
    s = name.replace("BOX DRAWINGS ", "")
    dirs = {"VERTICAL": "UD", "HORIZONTAL": "LR", "UP": "U", "DOWN": "D", "LEFT": "L", "RIGHT": "R"}
    out = {"U": 0, "D": 0, "L": 0, "R": 0}
    glob = None
    w = s.split()
    if w[0] in ("LIGHT", "DOUBLE"):
        glob = 1 if w[0] == "LIGHT" else 2
        s = " ".join(w[1:])
    for part in s.split(" AND "):
        ws = part.split()
        weight = glob
        if ws and ws[-1] in ("SINGLE", "DOUBLE", "LIGHT"):
            weight = 2 if ws[-1] == "DOUBLE" else 1
            ws = ws[:-1]
        if not ws:
            return None
        for d in ws:
            if d not in dirs or weight is None:
                return None
            for k in dirs[d]:
                out[k] = weight
    return out


def draw_box(p):
    g = [[0] * W for _ in range(H)]
    U, D, L, R = p["U"], p["D"], p["L"], p["R"]

    def vline(x, y0, y1):
        for y in range(max(0, y0), min(H - 1, y1) + 1):
            g[y][x] = 15

    def hline(y, x0, x1):
        for x in range(max(0, x0), min(W - 1, x1) + 1):
            g[y][x] = 15

    hd = L == 2 or R == 2
    vd = U == 2 or D == 2
    if U == 1: vline(VX, 0, DC if hd else HY)
    if D == 1: vline(VX, DD if hd else HY, H - 1)
    if L == 1: hline(HY, 0, DA if vd else VX)
    if R == 1: hline(HY, DB if vd else VX, W - 1)
    for x, side, other in ((DA, L, R), (DB, R, L)):
        anyh1 = L == 1 or R == 1
        if U == 2:
            end = DC if side == 2 else H - 1 if D == 2 else HY if anyh1 else DD if other == 2 else HY
            vline(x, 0, end)
        if D == 2:
            start = DD if side == 2 else 0 if U == 2 else HY if anyh1 else DC if other == 2 else HY
            vline(x, start, H - 1)
    for y, side, other in ((DC, U, D), (DD, D, U)):
        anyv1 = U == 1 or D == 1
        if L == 2:
            end = DA if side == 2 else W - 1 if R == 2 else VX if anyv1 else DB if other == 2 else VX
            hline(y, 0, end)
        if R == 2:
            start = DB if side == 2 else 0 if L == 2 else VX if anyv1 else DA if other == 2 else VX
            hline(y, start, W - 1)
    return g


def rect(x0, y0, x1, y1, v=15):
    return [[v if x0 <= x < x1 and y0 <= y < y1 else 0 for x in range(W)] for y in range(H)]


def special(cp):
    """Box drawing, blocks, shades: drawn on the grid, or None."""
    if cp == 0x2591: return rect(0, 0, W, H, 4)
    if cp == 0x2592: return rect(0, 0, W, H, 8)
    if cp == 0x2593: return rect(0, 0, W, H, 12)
    if cp == 0x2588: return rect(0, 0, W, H)
    if cp == 0x2580: return rect(0, 0, W, H // 2)                  # upper half
    if cp == 0x2594: return rect(0, 0, W, H // 8)                  # upper eighth
    if cp == 0x2595: return rect(W - 1, 0, W, H)                   # right eighth
    if 0x2581 <= cp <= 0x2587:                                     # lower 1/8 .. 7/8
        k = cp - 0x2580
        return rect(0, H - H * k // 8, W, H)
    if 0x2589 <= cp <= 0x258F:                                     # left 7/8 .. 1/8
        k = 0x2590 - cp
        return rect(0, 0, W * k // 8, H)
    if cp == 0x2590: return rect(W // 2, 0, W, H)                  # right half
    quads = {0x2596: "3", 0x2597: "4", 0x2598: "1", 0x2599: "134", 0x259A: "14", 0x259B: "123",
             0x259C: "124", 0x259D: "2", 0x259E: "23", 0x259F: "234"}
    if cp in quads:
        g = [[0] * W for _ in range(H)]
        for q in quads[cp]:
            x0 = 0 if q in "13" else W // 2
            y0 = 0 if q in "12" else H // 2
            for y in range(y0, y0 + H // 2):
                for x in range(x0, x0 + W // 2):
                    g[y][x] = 15
        return g
    if cp == 0x25A0: return rect(1, 5, 7, 11)                      # black square
    name = unicodedata.name(chr(cp), "")
    if name.startswith("BOX DRAWINGS"):
        p = box_parts(name)
        if p:
            return draw_box(p)
    return None


def load(path, size, wght):
    f = ImageFont.truetype(path, size)
    if wght is not None:
        try:
            axes = f.get_variation_axes()
            f.set_variation_by_axes([wght if a.get("name") in (b"Weight", "Weight") else a["default"] for a in axes])
        except Exception:
            pass
    return f


def auto_size(path, wght):
    best = None
    for s in [x / 2 for x in range(16, 40)]:
        f = load(path, s, wght)
        top = f.getbbox("ЙÅ|", anchor="ls")[1]
        bot = f.getbbox("gjpqyру|", anchor="ls")[3]
        if f.getlength("M") <= 8.4 and bot - top <= H:
            best = s
    return best


def ink(f, cp):
    """The code point drawn alone, as bytes (to compare with .notdef's)."""
    img = Image.new("L", (32, 32), 0)
    ImageDraw.Draw(img).text((8, 24), chr(cp), font=f, fill=255, anchor="ls")
    return img.tobytes()


def has_glyph(f, cp):
    if cp == 0x20 or cp == 0xA0:
        return True
    if not any(ink(f, cp)):
        return unicodedata.category(chr(cp)) == "Zs"     # spaces have no ink
    return True


SS = 4                 # supersampling: glyphs are drawn at 4x and averaged down
SAMPLE = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZабвгдежзийклмнопрстуфхцчшщъыьэюя0123456789"


def coverage(f4, ch, x4, y4):
    """ch drawn at 4x with its pen at (x4, y4) in the cell (4x units): the 8x16
    coverage (0..1), and the share of its ink that fell outside the cell."""
    img = Image.new("L", (W * SS * 3, H * SS), 0)
    ImageDraw.Draw(img).text((W * SS + x4, y4), ch, font=f4, fill=255, anchor="ls")
    total = sum(img.tobytes())
    cell = img.crop((W * SS, 0, 2 * W * SS, H * SS))
    inside = sum(cell.tobytes())
    small = cell.resize((W, H), Image.BOX)
    px = small.load()
    cov = [[px[x, y] / 255.0 for x in range(W)] for y in range(H)]
    return cov, (1 - inside / total) if total else 0.0


def sharpness(cov):
    """Ink packed into whole pixels scores high, ink smeared over two scores low."""
    return sum(v * v for row in cov for v in row)


def snapped(f4, ch, base4, dy, max_shift=2):
    """The horizontal shift (quarter pixels, within +-max_shift of centred) that
    puts the glyph's stems on whole pixels: the sharpest coverage."""
    adv4 = f4.getlength(ch)
    x0 = (W * SS - adv4) / 2
    best = None
    for dx in range(-max_shift, max_shift + 1):
        cov, lost = coverage(f4, ch, round(x0 + dx), base4 + dy)
        if lost > 0.02:
            continue
        s = sharpness(cov) - 0.001 * abs(dx)            # equal: the nearer to centred
        if best is None or s > best[0]:
            best = (s, cov)
    if best is None:
        best = (0, coverage(f4, ch, round(x0), base4 + dy)[0])
    return best[1]


def normalize_stems(g, target):
    """Every vertical stroke (ink in one column for 5 rows or more) made exactly
    target pixels wide, so all letters have the same weight: a 2-pixel stem of
    a light font loses its weaker column, a 1-pixel stem of a bold font gains
    the stronger neighbour. Pixels that belong to a horizontal stroke (ink
    beside the stem on the other side) are left alone."""
    ink = lambda y, x: 0 <= x < W and g[y][x] >= 8
    col = [sum(1 for y in range(H) if ink(y, x)) for x in range(W)]
    x = 0
    while x < W:
        if col[x] < 5:
            x += 1
            continue
        x0 = x
        while x + 1 < W and col[x + 1] >= 5:
            x += 1
        x1 = x
        x += 1
        width = x1 - x0 + 1
        rows = [y for y in range(H) if any(ink(y, c) for c in range(x0, x1 + 1))]
        if width > target and width <= target + 1:
            # drop the weaker edge column where the stem alone is inked
            left = sum(g[y][x0] for y in rows)
            right = sum(g[y][x1] for y in rows)
            drop, outside = (x0, x0 - 1) if left < right else (x1, x1 + 1)
            for y in rows:
                if not ink(y, outside):
                    g[y][drop] = min(g[y][drop], 3)
        elif width < target:
            # widen into the side with more grey (where the ink leaned)
            lsum = sum(g[y][x0 - 1] for y in rows) if x0 > 0 else -1
            rsum = sum(g[y][x1 + 1] for y in rows) if x1 + 1 < W else -1
            add, beyond = (x0 - 1, x0 - 2) if lsum > rsum else (x1 + 1, x1 + 2)
            if 0 <= add < W:
                for y in rows:
                    stem_ink = any(ink(y, c) for c in range(x0, x1 + 1))
                    if stem_ink and not ink(y, beyond):
                        g[y][add] = 15
    return g


def curve(v, lo, hi):
    """Light anti-aliasing: faint edges dropped, strong ones made solid."""
    if v <= lo:
        return 0
    if v >= hi:
        return 15
    return int(round(15 * (v - lo) / (hi - lo)))


def render(path, size=None, wght=None, gamma=1.0, baseline=None, cps=None, lo=0.2, hi=0.7, stem=0):
    size = size or auto_size(path, wght)
    f = load(path, size, wght)
    f4 = load(path, size * SS, wght)
    top = f.getbbox("ЙÅ|", anchor="ls")[1]
    bot = f.getbbox("gjpqyру|", anchor="ls")[3]
    if baseline is None:
        baseline = (H - (bot - top)) // 2 - top
    base4 = baseline * SS
    # one vertical shift for the whole font (quarter pixels), so the baseline
    # stays common: the one that puts the sample's horizontal strokes on rows
    dy = max(range(-2, 2), key=lambda d: sum(sharpness(snapped(f4, c, base4, d)) for c in SAMPLE))
    # .notdef's ink: a code point that draws exactly it is missing from the font
    notdef = ink(f, 0x4E00)            # a CJK ideograph: no Latin monospace font has it (Fira has U+E000)
    if not any(notdef):
        notdef = None
    if cps is None:
        cps = sorted({cp for a, b in RANGES for cp in range(a, b + 1)} | set(EXTRA))

    def glyph(cp):
        sp = special(cp)
        if sp is not None:
            return sp
        if unicodedata.category(chr(cp)) in ("Mn", "Me", "Cf", "Cc") and cp not in EXTRA:
            return None                                   # combining marks, format controls: no cell of their own
        if not has_glyph(f, cp):
            return None
        if notdef is not None and cp not in (0x20, 0xA0) and ink(f, cp) == notdef:
            return None
        cov = snapped(f4, chr(cp), base4, dy)
        g = [[curve(v ** gamma, lo, hi) for v in row] for row in cov]
        return normalize_stems(g, stem) if stem else g

    out = []          # (cp, rows)
    for cp in cps:
        g = glyph(cp)
        if g is not None:
            out.append((cp, g))
    # glyph 0: the replacement character
    rep = [g for cp, g in out if cp == 0xFFFD] or [g for cp, g in out if cp == ord("?")]
    return [(0xFFFD, rep[0])] + [(cp, g) for cp, g in out if cp != 0xFFFD], size, baseline


def load_bdf(path):
    """An 8x16 BDF bitmap font (Terminus ter-u16n/b): {code point: 16 row bytes, bit 7 left}."""
    glyphs, cp, rows, in_bitmap = {}, None, [], False
    for line in open(path, encoding="latin-1"):
        line = line.strip()
        if line.startswith("ENCODING"):
            cp = int(line.split()[1])
        elif line.startswith("BBX"):
            w, h, xo, yo = map(int, line.split()[1:5])
            if (w, h) != (W, H):
                raise SystemExit(f"{path}: glyph {cp} is {w}x{h}, not {W}x{H}")
        elif line == "BITMAP":
            rows, in_bitmap = [], True
        elif line == "ENDCHAR":
            in_bitmap = False
            if cp is not None and cp >= 0 and len(rows) == H:
                glyphs[cp] = rows
        elif in_bitmap:
            rows.append(int(line[:2], 16))
    return glyphs


def smooth_diagonals(g, level):
    """Light anti-aliasing for a bitmap glyph: on a diagonal step (two ink
    pixels touching only at a corner) both empty corner pixels get a faint
    level. Stems, right angles and the inside of an L are left exactly as drawn."""
    ink = lambda y, x: 0 <= y < H and 0 <= x < W and g[y][x] == 15
    out = [row[:] for row in g]
    for y in range(H):
        for x in range(W):
            if g[y][x]:
                continue
            for dy, dx in ((-1, -1), (-1, 1), (1, -1), (1, 1)):
                # neighbours on both sides of this corner inked, the corner pixel between them empty
                if ink(y + dy, x) and ink(y, x + dx) and not ink(y + dy, x + dx):
                    out[y][x] = max(out[y][x], level)
    return out


def render_bdf(path, cps=None, smooth=5, fallback=None):
    """The BDF's glyphs; code points it lacks from the grid-drawn set
    (special()) or, given a TrueType fallback, from it (snapped, as render())."""
    bdf = load_bdf(path)
    if cps is None:
        cps = sorted({cp for a, b in RANGES for cp in range(a, b + 1)} | set(EXTRA))
    out = []
    missing = []
    for cp in cps:
        if cp in bdf:
            g = [[15 if r >> (7 - x) & 1 else 0 for x in range(W)] for r in bdf[cp]]
            boxlike = 0x2500 <= cp <= 0x259F            # frames and blocks stay sharp
            out.append((cp, g if boxlike or not smooth else smooth_diagonals(g, smooth)))
        else:
            sp = special(cp)
            if sp is not None:
                out.append((cp, sp))
            elif cp != 0xFFFD:
                missing.append(cp)
    if fallback and missing:
        extra, _, _ = render(fallback, cps=missing + [0x3F, 0xFFFD])
        have = {cp for cp, _ in out}
        out += [(cp, g) for cp, g in extra if cp not in have and cp in missing]
        out.sort(key=lambda e: e[0])
    rep = [g for cp, g in out if cp == 0xFFFD] or [g for cp, g in out if cp == ord("?")]
    return [(0xFFFD, rep[0])] + [(cp, g) for cp, g in out if cp != 0xFFFD]


def write_header(glyphs, out, note):
    n = len(glyphs)
    lines = [f"/* Generated by tools/mkcellfont.py: {note}. Do not edit.",
             " * The fonts are licensed under the SIL Open Font License 1.1 (fonts/OFL-*.txt). */",
             "#include <stdint.h>",
             f"#define FONT_GLYPHS {n}",
             "/* glyph-major: font_terminus_bits[glyph * 16 + row], left pixel in the low nibble, 4-bit coverage */",
             f"static const uint32_t font_terminus_bits[{n} * 16] __attribute__((aligned(4))) = {{"]
    for i, (cp, g) in enumerate(glyphs):
        words = []
        for y in range(H):
            v = 0
            for x in range(W):
                v |= g[y][x] << (4 * x)
            words.append(f"0x{v:08X}")
        lines.append(f"    /* U+{cp:04X} */ " + ", ".join(words) + ",")
    lines.append("};")
    # ranges of consecutive code points with consecutive glyphs (glyph 0 is outside them)
    ranges = []
    for i, (cp, _) in enumerate(glyphs[1:], start=1):
        if ranges and ranges[-1][1] == cp - 1 and ranges[-1][2] + (cp - ranges[-1][0]) == i:
            ranges[-1][1] = cp
        else:
            ranges.append([cp, cp, i])
    lines.append("typedef struct { uint16_t first, last, glyph; } font_range_t;")
    lines.append(f"#define FONT_RANGES {len(ranges)}")
    lines.append(f"static const font_range_t font_map[{len(ranges)}] = {{")
    for a, b, gi in ranges:
        lines.append(f"    {{0x{a:04X}, 0x{b:04X}, {gi}}},")
    lines.append("};")
    lines.append(f"static const uint16_t font_cp[{n}] = {{")
    for k in range(0, n, 12):
        lines.append("    " + ", ".join(f"0x{cp:04X}" for cp, _ in glyphs[k:k + 12]) + ",")
    lines.append("};")
    open(out, "w").write("\n".join(lines) + "\n")
    return n, len(ranges)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("font")
    ap.add_argument("out")
    ap.add_argument("--size", type=float)
    ap.add_argument("--wght", type=float)
    ap.add_argument("--gamma", type=float, default=1.0)
    ap.add_argument("--baseline", type=int)
    ap.add_argument("--lo", type=float, default=0.25, help="coverage below this is background")
    ap.add_argument("--hi", type=float, default=0.65, help="coverage above this is full ink")
    ap.add_argument("--stem", type=int, default=1, help="vertical stroke width in pixels (0: as drawn)")
    ap.add_argument("--smooth", type=int, default=5, help="BDF: the level (0..15) on diagonal steps, 0 for none")
    ap.add_argument("--fallback", help="BDF: a TrueType font for the code points the BDF lacks")
    a = ap.parse_args()
    if a.font.endswith(".bdf"):
        glyphs = render_bdf(a.font, smooth=a.smooth, fallback=a.fallback)
        note = f"{a.font.split('/')[-1]}, 8x16 bitmaps, diagonal steps at level {a.smooth}/15"
        if a.fallback:
            note += f"; missing letters from {a.fallback.split('/')[-1]}"
        n, nr = write_header(glyphs, a.out, note)
        print(f"{a.out}: {note}; {n} glyphs ({n * 64 // 1024} KB), {nr} ranges")
        return
    glyphs, size, base = render(a.font, a.size, a.wght, a.gamma, a.baseline, lo=a.lo, hi=a.hi, stem=a.stem)
    note = (f"{a.font.split('/')[-1]} at {size} px, baseline row {base}, stems snapped to pixels and "
            f"{a.stem} px wide, curve {a.lo:g}..{a.hi:g}")
    n, nr = write_header(glyphs, a.out, note)
    print(f"{a.out}: {note}; {n} glyphs ({n * 64 // 1024} KB), {nr} ranges")


if __name__ == "__main__":
    main()
