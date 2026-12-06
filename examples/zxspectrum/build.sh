#!/bin/bash
# examples/zxspectrum/build.sh [OUT.elf]: the ZX Spectrum emulator, built with tools/fkcc.
# -ffixed-r9: the Thumb-2 Z80 dispatcher (z80_arm.S) keeps the machine's state in r9.
set -e
D="$(cd "$(dirname "$0")" && pwd)"
"$D/../../tools/fkcc" -O2 -I"$D" -o "${1:-zx.elf}" "$D/main.c" "$D/Z80.c" "$D/z80_arm.S" \
    -- -ffixed-r9 -DZXSPECTRUM=1 -DEXECZ80=1 -DLSB_FIRST=1
