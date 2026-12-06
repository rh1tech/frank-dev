#!/usr/bin/env python3
"""fontpreview.py OUT.png FONT.ttf [--size PX] [--wght W] [--gamma G]: a commander
and an editor screen (80x30 at 640x480) drawn with a cell font exactly as the
board draws it: 16-level blend of the cell's colours, BGR555 output.
SPDX-License-Identifier: GPL-3.0-or-later"""
import argparse
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(__file__))
import mkcellfont  # noqa: E402

PAL = [0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
       0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF]
COLS, ROWS = 80, 30


class Screen:
    def __init__(self):
        self.c = [[(32, 0x07)] * COLS for _ in range(ROWS)]

    def put(self, x, y, s, attr):
        if isinstance(s, str):
            s = s.encode("cp866", errors="replace")
        for i, b in enumerate(s):
            if 0 <= x + i < COLS:
                self.c[y][x + i] = (b, attr)

    def fill(self, x, y, w, h, ch, attr):
        for yy in range(y, y + h):
            self.put(x, yy, bytes([ch]) * w, attr)

    def frame(self, x, y, w, h, attr, title=None):
        B = lambda u: chr(u).encode("cp866")
        self.put(x, y, B(0x2554) + B(0x2550) * (w - 2) + B(0x2557), attr)
        for yy in range(y + 1, y + h - 1):
            self.put(x, yy, B(0x2551), attr)
            self.put(x + w - 1, yy, B(0x2551), attr)
        self.put(x, y + h - 1, B(0x255A) + B(0x2550) * (w - 2) + B(0x255D), attr)
        if title:
            self.put(x + (w - len(title) - 2) // 2, y, " " + title + " ", attr)


def commander():
    s = Screen()
    A = 0x1B   # cyan on blue
    s.fill(0, 0, COLS, ROWS, 32, A)
    for px, path in ((0, r"C:\SRC"), (40, r"C:\ИГРЫ")):
        s.frame(px, 0, 40, 27, A, path)
        B = lambda u: chr(u).encode("cp866")
        s.put(px + 13, 1, B(0x2502), A)
        s.put(px + 26, 1, B(0x2502), A)
        s.put(px + 4, 1, "Name", 0x1E)
        s.put(px + 17, 1, "Name", 0x1E)
        s.put(px + 30, 1, "Name", 0x1E)
        for yy in range(2, 24):
            s.put(px + 13, yy, B(0x2502), A)
            s.put(px + 26, yy, B(0x2502), A)
        s.put(px, 24, B(0x255F) + B(0x2500) * 38 + B(0x2562), A)
    left = ["..", "examples", "include", "main.c", "gfx.c", "net.c", "sprites.c", "tetris.c",
            "util.h", "Makefile", "README.txt", "доклад.txt", "рисунок.bmp", "project.rsp"]
    right = ["..", "Тетрис.c", "змейка.c", "doom.elf", "nes.elf", "music.wav", "заметки.txt",
             "очень_длинное.c"]
    for i, n in enumerate(left):
        col, row = divmod(i, 22)
        s.put(1 + col * 13, 2 + row, n[:12], 0x1F if i in (1, 2) else A)
    s.put(1, 5, "main.c      ", 0x30)
    for i, n in enumerate(right):
        s.put(41, 2 + i, n[:12], A)
    s.put(1, 25, "main.c         4 812  06.12.26  13:40", A)
    s.put(41, 25, "Тетрис.c       9 140  05.12.26  22:17", A)
    s.put(0, 27, r"C:\SRC>tcc -run main.c", 0x07)
    s.fill(0, 28, COLS, 1, 32, 0x07)
    keys = ["Help", "Menu", "View", "Edit", "Copy", "RenMov", "Mkdir", "Delete", "PullDn", "Quit"]
    x = 0
    for i, k in enumerate(keys):
        s.put(x, 29, str(i + 1), 0x07)
        x += len(str(i + 1))
        s.put(x, 29, (k + "      ")[:6], 0x30)
        x += 6 + (1 if i < 9 else 0)
    return s


def editor():
    s = Screen()
    s.fill(0, 0, COLS, 1, 32, 0x70)
    s.put(2, 0, "File  Edit  Search  Run  Compile  Debug  Options  Window  Help", 0x70)
    for k, ch in ((2, "F"), (8, "E"), (14, "S"), (22, "R"), (27, "C"), (36, "D"), (43, "O"), (52, "W"), (60, "H")):
        s.put(k, 0, ch, 0x74)
    s.fill(0, 1, COLS, 28, 0xB1, 0x17)
    s.fill(1, 2, 78, 26, 32, 0x1E)
    s.frame(0, 1, 80, 27, 0x1F, "TETRIS.C")
    code = [
        ("#include <fk/text.h>", 0x1A),
        ("#include <fk/keys.h>", 0x1A),
        ("", 0x1E),
        ("/* Тетрис: поле 10x20, фигуры из семи видов */", 0x17),
        ("static const uint16_t shapes[7][4] = {", 0x1E),
        ("    { 0x0F00, 0x2222, 0x00F0, 0x4444 },   // I", 0x1E),
        ("    { 0x0660, 0x0660, 0x0660, 0x0660 },   // O", 0x1E),
        ("};", 0x1E),
        ("", 0x1E),
        ("int main(int argc, char **argv)", 0x1E),
        ("{", 0x1E),
        ("    int x = 4, y = 0, rot = 0, score = 0;", 0x1E),
        ("    fk_text_clear(0x1F);", 0x1E),
        ("    while (!fk_break_requested()) {", 0x1E),
        ("        fk_key_t k;", 0x1E),
        ("        if (fk_key_get(&k) && k.code == FK_KEY_LEFT && x > 0)", 0x1E),
        ("            x--;", 0x1E),
        ("        printf(\"Счёт: %d  lines=%d  0O1lI|\\n\", score, y);", 0x1E),
        ("        fk_sleep_ms(16);   // ~60 Hz", 0x1E),
        ("    }", 0x1E),
        ("    return 0;", 0x1E),
        ("}", 0x1E),
    ]
    kw = ("int", "static", "const", "while", "if", "return", "char", "uint16_t")
    for i, (line, attr) in enumerate(code):
        s.put(2, 2 + i, line, attr)
        if attr == 0x1E:
            import re
            for m in re.finditer(r"\b[A-Za-z_]+\b", line):
                if m.group(0) in kw:
                    s.put(2 + m.start(), 2 + i, m.group(0), 0x1F)
            for m in re.finditer(r'"[^"]*"', line):
                s.put(2 + m.start(), 2 + i, m.group(0), 0x1B)
            k = line.find("//")
            if k >= 0:
                s.put(2 + k, 2 + i, line[k:], 0x17)
    s.put(2, 2 + 16, "            ", 0x1E)
    s.put(2, 2 + 16, "            x--;", 0x3E)
    s.put(2, 27, " 18:13 ", 0x1F)
    s.fill(0, 28, COLS, 1, 32, 0x70)
    s.fill(0, 29, COLS, 1, 32, 0x70)
    s.put(1, 29, "F1 Help  F2 Save  F3 Open  Alt+F9 Compile  F9 Make  Ctrl+F9 Run  Alt+X Exit", 0x70)
    for word in ("F1", "F2", "F3", "Alt+F9", "F9", "Ctrl+F9", "Alt+X"):
        k = " F1 Help  F2 Save  F3 Open  Alt+F9 Compile  F9 Make  Ctrl+F9 Run  Alt+X Exit".find(" " + word + " ")
        s.put(k + 1, 29, word, 0x74)
    return s


def q5(v):
    v = max(0, min(255, int(round(v))))
    return (v >> 3) * 255 // 31


def draw(scr, glyphs):
    img = Image.new("RGB", (COLS * 8, ROWS * 16))
    px = img.load()
    for cy in range(ROWS):
        for cx in range(COLS):
            ch, at = scr.c[cy][cx]
            fg, bg = PAL[at & 15], PAL[at >> 4]
            g = glyphs[ch]
            for y in range(16):
                for x in range(8):
                    k = g[y][x]
                    col = tuple(q5(((bg >> s) & 255) + (((fg >> s) & 255) - ((bg >> s) & 255)) * k / 15)
                                for s in (16, 8, 0))
                    px[cx * 8 + x, cy * 16 + y] = col
    return img


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("font")
    ap.add_argument("--size", type=float)
    ap.add_argument("--wght", type=float)
    ap.add_argument("--gamma", type=float, default=1.0)
    a = ap.parse_args()
    glyphs, size, base = mkcellfont.render(a.font, a.size, a.wght, a.gamma)
    a1, a2 = draw(commander(), glyphs), draw(editor(), glyphs)
    out = Image.new("RGB", (640, 960))
    out.paste(a1, (0, 0))
    out.paste(a2, (0, 480))
    out.save(a.out)
    print(f"{a.out}: {os.path.basename(a.font)} {size} px, baseline {base}")


if __name__ == "__main__":
    main()
