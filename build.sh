#!/bin/bash
# frank-dev — build for one board: ./build.sh [BOARD] [-clean] [-uart]
#   BOARD: M2 (default M2), or HOST (SDL2 on this machine: host/, with the unit tests)
#   -uart: the console on the UART and the native USB port a host (USB keyboards):
#          the release build, in build-<board>-uart
# Output: build-<board>[-uart]/<board>_frank-dev.uf2
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
BOARD=M2; CLEAN=0; CONSOLE=""
for a in "$@"; do
    case $a in
        -clean) CLEAN=1 ;;
        -uart) CONSOLE="-DFRANK_CONSOLE=uart" ;;
        -usb) CONSOLE="-DFRANK_CONSOLE=usb" ;;
        -h|--help) sed -n 2,4p "$0"; exit 0 ;;
        *) BOARD=$(echo "$a" | tr a-z A-Z) ;;
    esac
done
if [ "$BOARD" = HOST ]; then   # the firmware on SDL2, on this machine (host/)
    B=build-host; [ $CLEAN = 1 ] && rm -rf "$B"
    cmake -S host -B "$B" && cmake --build "$B"
    "$B/frank_dev_tests"
    echo "$B/frank_dev_host [-sd DIR] [-scale N]"; exit 0
fi
B=build-$(echo "$BOARD" | tr A-Z a-z)
[ "$CONSOLE" = "-DFRANK_CONSOLE=uart" ] && B="$B-uart"
[ $CLEAN = 1 ] && rm -rf "$B"
: "${PICO_SDK_PATH:=$HOME/pico/pico-sdk}"
cmake -S . -B "$B" -G Ninja -DFRANK_BOARD="$BOARD" -DPICO_SDK_PATH="$PICO_SDK_PATH" $CONSOLE ${FRANK_SDK:+-DFRANK_SDK=$FRANK_SDK}
cmake --build "$B"
ls -1 "$B"/*.uf2
