#!/bin/bash
# examples/prince/build.sh [OUT.elf]: Prince of Persia (SDLPoP, as frank-prince
# runs it) as a frank-dev program, built with tools/fkcc.
set -e
D="$(cd "$(dirname "$0")" && pwd)"
SRC=$(ls "$D"/pop/*.c | grep -v -e '/main.c$')
"$D/../../tools/fkcc" -O2 -w -o "${1:-prince.elf}" \
    -I"$D/shim" -I"$D/port" -I"$D/port/SDL2" -I"$D/pop" -I"$D" \
    -DPOP_RP2350 -DRP_SDL_FEATURE_WINDOW=0 -DRP_SDL_FEATURE_MESSAGEBOX=0 -DRP_SDL_FEATURE_AUDIO=1 \
    -DRP_SDL_FEATURE_JOYSTICK=0 -DRP_SDL_FEATURE_GAMECONTROLLER=0 -DRP_SDL_FEATURE_HAPTIC=0 -DSTBI_NO_THREAD_LOCALS \
    $SRC "$D/port/SDL_port.c" "$D/port/stb_image_impl.c" "$D/port/pop_main.c" "$D/port/setjmp.S" "$D/glue.c" \
    -- -include "$D/shim/prince_libc.h"
