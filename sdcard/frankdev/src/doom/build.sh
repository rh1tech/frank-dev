#!/bin/bash
# examples/doom/build.sh [OUT.elf]: DOOM (doomgeneric) as a frank-dev program, with tools/fkcc
set -e
D="$(cd "$(dirname "$0")" && pwd)"
"$D/../../tools/fkcc" -O2 -w -o "${1:-doom.elf}" -I"$D/shim" -I"$D/dg" -I"$D/snd" -I"$D" \
    -DCMAP256 -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=240 -DNORMALUNIX -DLINUX -DFEATURE_SOUND \
    -DPICO_BUILD=1 -DUSE_EMU8950_OPL=1 -DEMU8950_NO_RATECONV=1 -DEMU8950_NO_TIMER=1 -DEMU8950_NO_TEST_FLAG=1 -DEMU8950_NO_TLL=1 \
    "$D"/dg/*.c "$D"/snd/*.c "$D/i_fksound.c" "$D/doomgeneric_fk.c" -- -include "$D/shim/doom_libc.h" -fms-extensions -fno-strict-aliasing
