#!/bin/bash
# frank-dev — the examples onto the board's card, under /frankdev:
#   tools/card.sh [PORT]
# games/, demos/, lua/, utils/ keep their names; the rest of examples/ goes to
# /frankdev/examples, the ZX Spectrum's sources to /frankdev/zx, DOOM's and
# Prince of Persia's to /frankdev/src (gcc @doom.gcc, gcc @prince.gcc there),
# gcc 2.95.3's cc1 to /frankdev/gcc.
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
PORT=${1:-$(ls /dev/cu.usbmodem*01 2>/dev/null | head -1)}
PY=${FRANK_SDK:-frank-sdk}/mcp/.venv/bin/python
put() { "$PY" tools/upload.py "$1" "$2" "$PORT" | tail -1; }
for d in games demos lua utils; do
    for f in examples/$d/*; do put "$f" "/frankdev/$d/$(basename "$f")"; done
done
for f in examples/*.c examples/*.lua examples/README.md; do put "$f" "/frankdev/examples/$(basename "$f")"; done
for f in examples/zxspectrum/*.c examples/zxspectrum/*.h examples/zxspectrum/zx.rsp; do
    put "$f" "/frankdev/zx/$(basename "$f")"
done
# Prince of Persia and DOOM, built here (their game files: examples/prince/README.md,
# DOOM's WADs in /idtech1); gcc 2.95.3's cc1 for the gcc command
if command -v arm-none-eabi-gcc >/dev/null; then
    T=$(mktemp -d)
    examples/prince/build.sh "$T/prince.elf" >/dev/null 2>&1 && put "$T/prince.elf" /frankdev/games/prince.elf
    examples/doom/build.sh "$T/doom.elf" >/dev/null 2>&1 && put "$T/doom.elf" /frankdev/games/doom.elf
    tools/gcc295/build.sh >/dev/null 2>&1 && put build-gcc295/cc1.elf /frankdev/gcc/cc1.elf
    rm -rf "$T"
fi
"$PY" tools/uploaddir.py examples/doom /frankdev/src/doom "$PORT" --skip doom.elf | tail -1
"$PY" tools/uploaddir.py examples/prince /frankdev/src/prince "$PORT" | tail -1
