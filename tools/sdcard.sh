#!/bin/bash
# frank-dev — everything the SD card needs, laid out as its root, in sdcard/:
#   tools/sdcard.sh [DIR]          (DIR: sdcard/ by default)
# Copy DIR's contents to the card's root (FAT32), or let tools/card.sh upload
# them over the console. Under frankdev/:
#   games/ demos/ lua/ utils/      the examples by kind (a game in a directory of its own goes whole)
#   examples/                      the rest of examples/ (C and Lua)
#   zx/                            the ZX Spectrum emulator, built (zx.elf), and its sources
#   src/doom, src/prince           DOOM's and Prince of Persia's sources (gcc @doom.gcc there)
#   games/doom.elf, prince.elf     the two, built here; gcc/cc1.elf: gcc 2.95.3 for the gcc command
#   lang/                          the languages' interpreters, languages.ini, their libraries (tools/langs.sh)
#   bbcbasic/ python/ js/ ...      each language's examples
#   players/                       the players for Make firmware's other boards, if tools/players.sh made them
#   tmp/                           programs' temporary files (TMPDIR)
# Not here: the games' data (DOOM's WADs in /idtech1, Prince of Persia's files:
# examples/prince/README.md), which are not ours to give.
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
OUT=${1:-sdcard}
D="$OUT/frankdev"
rm -rf "$OUT"
mkdir -p "$D/examples" "$D/zx" "$D/src" "$D/tmp"
for d in games demos lua utils; do
    mkdir -p "$D/$d"
    cp -R examples/$d/. "$D/$d/"
done
cp examples/*.c examples/*.lua examples/README.md "$D/examples/"
cp examples/zxspectrum/*.c examples/zxspectrum/*.h examples/zxspectrum/zx.rsp examples/zxspectrum/README.md "$D/zx/"
cp -R examples/doom "$D/src/doom"
cp -R examples/prince "$D/src/prince"
rm -f "$D/src/doom/doom.elf"
# built here: DOOM, Prince of Persia, the ZX Spectrum, gcc 2.95.3's cc1, the languages
examples/prince/build.sh "$D/games/prince.elf" >/dev/null
examples/doom/build.sh "$D/games/doom.elf" >/dev/null
examples/zxspectrum/build.sh "$D/zx/zx.elf" >/dev/null   # (with the Thumb-2 Z80 core; the card's sources build without it)
tools/gcc295/build.sh >/dev/null
mkdir -p "$D/gcc" && cp build-gcc295/cc1.elf "$D/gcc/"
tools/langs.sh >/dev/null
cp -R build-lang/card/lang "$D/lang"
for l in bbcbasic python js lisp pascal forth wren asm java perl tcl berry scheme; do
    cp -R examples/$l "$D/$l"
done
echo "temporary files of programs (TMPDIR)" > "$D/tmp/README.txt"
# the players for other boards (Make firmware's choice of board), when tools/players.sh has made them
if [ -f build-players/out/players.txt ]; then
    mkdir -p "$D/players" && cp -R build-players/out/. "$D/players/"
fi
find "$OUT" -name .DS_Store -delete
echo "$OUT/: $(find "$OUT" -type f | wc -l | tr -d ' ') files, $(du -sk "$OUT" | cut -f1) KB: copy its contents to the card's root"
