#!/bin/bash
# frank-dev — build for one board: ./build.sh [BOARD] [-clean] [-uart]
#   BOARD: M2 (default), M1, NA, Z0, FZ, FN, OL, or HOST (SDL2 on this machine: host/, with the unit tests)
#   -uart: the console on the UART and the native USB port a host (USB keyboards):
#          the release build, in build-<board>-uart
#   -pio:  HDMI through PIO (frank-sdk hdmi_pio) instead of HSTX, in build-<board>-pio
#   -vga:  VGA instead of HDMI (frank-sdk vga_pio, the 2-bit ladder), in build-<board>-vga
# Output: build-<board>[-uart]/<board>_frank-dev.uf2
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
BOARD=M2; CLEAN=0; CONSOLE=""; HDMI=""
for a in "$@"; do
    case $a in
        -clean) CLEAN=1 ;;
        -uart) CONSOLE="-DFRANK_CONSOLE=uart" ;;
        -usb) CONSOLE="-DFRANK_CONSOLE=usb" ;;
        -pio) HDMI="-DFRANK_HDMI_BACKEND=pio" ;;
        -vga) HDMI="-DFRANK_VIDEO_OUT=vga -DFRANK_VGA_BACKEND=pio" ;;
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
[ "$HDMI" = "-DFRANK_HDMI_BACKEND=pio" ] && B="$B-pio"
[ "${HDMI#-DFRANK_VIDEO_OUT=vga}" != "$HDMI" ] && B="$B-vga"
[ $CLEAN = 1 ] && rm -rf "$B"
: "${PICO_SDK_PATH:=$HOME/pico/pico-sdk}"
cmake -S . -B "$B" -G Ninja -DFRANK_BOARD="$BOARD" -DPICO_SDK_PATH="$PICO_SDK_PATH" $CONSOLE $HDMI ${FRANK_SDK:+-DFRANK_SDK=$FRANK_SDK}
cmake --build "$B"
ls -1 "$B"/*.uf2
