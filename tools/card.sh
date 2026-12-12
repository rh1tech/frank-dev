#!/bin/bash
# frank-dev — the examples onto the board's card, under /frankdev:
#   tools/card.sh [PORT]
# games/, demos/, lua/, utils/ keep their names (a game in a directory of its
# own, games/zopa, goes whole); the rest of examples/ goes to
# /frankdev/examples, the ZX Spectrum's sources to /frankdev/zx, DOOM's and
# Prince of Persia's to /frankdev/src (gcc @doom.gcc, gcc @prince.gcc there),
# gcc 2.95.3's cc1 to /frankdev/gcc; the players for other boards (tools/players.sh)
# to /frankdev/players; the languages (tools/langs.sh) to /frankdev/lang and their
# examples (examples/python...) to /frankdev/python...
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
PORT=${1:-$(ls /dev/cu.usbmodem*01 2>/dev/null | head -1)}
PY=${FRANK_SDK:-frank-sdk}/mcp/.venv/bin/python
put() { "$PY" tools/upload.py "$1" "$2" "$PORT" | tail -1; }
for d in games demos lua utils; do
    for f in examples/$d/*; do
        if [ -d "$f" ]; then "$PY" tools/uploaddir.py "$f" "/frankdev/$d/$(basename "$f")" "$PORT" | tail -1
        else put "$f" "/frankdev/$d/$(basename "$f")"; fi
    done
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
# the languages (tools/langs.sh: the interpreters and /frankdev/lang), and each one's examples
if command -v arm-none-eabi-gcc >/dev/null; then
    tools/langs.sh >/dev/null 2>&1 && "$PY" tools/uploaddir.py build-lang/card/lang /frankdev/lang "$PORT" | tail -1
fi
for d in bbcbasic python js lisp pascal forth wren asm java perl; do
    "$PY" tools/uploaddir.py examples/$d /frankdev/$d "$PORT" | tail -1
done
T=$(mktemp -d)
echo "temporary files of programs (TMPDIR)" > "$T/README.txt"
put "$T/README.txt" /frankdev/tmp/README.txt
rm -rf "$T"
# the players for other boards (Make firmware's choice of board), when tools/players.sh has made them
[ -f build-players/out/players.txt ] && "$PY" tools/uploaddir.py build-players/out /frankdev/players "$PORT" | tail -1
exit 0
