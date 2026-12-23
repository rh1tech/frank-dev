#!/bin/bash
# examples/zxspectrum/build.sh [OUT.elf [Z80CORE.o]]: the ZX Spectrum emulator, built with
# tools/fkcc; and the Z80 as an object for the compilers on the board (zx.rsp).
set -e
D="$(cd "$(dirname "$0")" && pwd)"
"$D/../../tools/fkcc" -O2 -I"$D" -o "${1:-zx.elf}" "$D/main.c" "$D/z80_zx.c" "$D/z80_zx.S"
# not with fkcc -c: the bus it calls (zx_in...) is main.c's, not the firmware's
[ -z "$2" ] || arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -O2 -ffreestanding \
    -nostdinc -isystem "$D/../../src/cc/include" -fno-common -fno-pic -fno-short-enums -fno-unwind-tables \
    -fno-asynchronous-unwind-tables -I"$D" -r -nostdlib -o "$2" "$D/z80_zx.c" "$D/z80_zx.S"
