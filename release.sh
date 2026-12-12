#!/bin/bash
# frank-dev — release images for every board: ./release.sh [A.BB]
# Output: release/<board>[-pio|-vga]_frank-dev_A_BB.uf2 (console on the UART: the native USB is the host),
#         release/players/ (the players for Make firmware's other boards: copy to the card's /frankdev/players),
#         release/card/ (the card's files, as tools/sdcard.sh makes them: copy to its root),
#         release/licences/ (THIRD-PARTY.md and the licence texts it names)
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
[ -n "$1" ] && echo "$1" > version.txt
V=$(tr -d '[:space:]' < version.txt); V=${V//./_}
mkdir -p release
# a board, and its video output where it has more than one (its HDMI as the board file has it:
# the HSTX's, or PIO's on M1 and Z0)
for t in "M2" "M2 -pio" "M2 -vga" "M1" "M1 -vga" "NA" "Z0" "FZ" "FN" "OL"; do
    set -- $t
    b=$1 v=$2
    ./build.sh "$b" -clean -uart $v >/dev/null
    l=$(echo "$b" | tr A-Z a-z)
    cp "build-$l-uart$v/${l}_frank-dev.uf2" "release/${l}$v""_frank-dev_$V.uf2"
    echo "release/${l}$v""_frank-dev_$V.uf2"
done
# the players: a program made on the board as a firmware for another board (tools/players.sh)
tools/players.sh >/dev/null
mkdir -p release/players
cp build-players/out/* release/players/
echo "release/players/"
# the card: the languages, the examples, the games built here (tools/sdcard.sh, as sdcard/)
tools/sdcard.sh release/card >/dev/null
echo "release/card/ (copy to the card's root)"
# the licences of what the firmware is made of (THIRD-PARTY.md), beside the images
L=release/licences; mkdir -p "$L"
cp LICENSE "$L/frank-dev-GPL-3.0.txt"
cp THIRD-PARTY.md "$L/"
cp third_party/tcc/COPYING "$L/TinyCC-LGPL-2.1.txt"
sed -n '/^\* Copyright (C) 1994/,/^\*\*\*\*/p' third_party/lua/lua.h | sed 's/^\* \{0,1\}//' > "$L/Lua-MIT.txt"
cp third_party/picomite/LICENSE "$L/PicoMite-pmimg-MIT.txt"
cp third_party/cjson/LICENSE "$L/cJSON-MIT.txt"
cp third_party/media/LICENSE.hxcmod "$L/HxCMod-Unlicense.txt"
cp third_party/regex/LICENSE "$L/tiny-regex-c-Unlicense.txt"
cp fonts/OFL-Terminus.txt fonts/OFL-FiraMono.txt "$L/"
cp frank-sdk/LICENSE "$L/frank-sdk-MIT.txt"
cp "${PICO_SDK_PATH:-$HOME/pico/pico-sdk}/LICENSE.TXT" "$L/Pico-SDK-BSD-3.txt"
# the languages' (THIRD-PARTY.md, "The languages on the card")
cp third_party/bbcbasic/licence-BBCSDL.txt "$L/BBC-BASIC-zlib.txt"
cp third_party/bbcbasic/licence-PicoBB.txt "$L/PicoBB-zlib.txt"
cp third_party/micropython/LICENSE "$L/MicroPython-MIT.txt"
cp third_party/quickjs/LICENSE "$L/QuickJS-MIT.txt"
cp third_party/ulisp/LICENSE "$L/uLisp-MIT.txt"
cp third_party/p2c/COPYING "$L/p2c-GPL-2.0.txt"
cp third_party/pforth/license.txt "$L/pForth-0BSD.txt"
cp third_party/wren/LICENSE "$L/Wren-MIT.txt"
cp third_party/minijvm/LICENSE "$L/miniJVM.txt"
cp third_party/perl/Artistic "$L/Perl-Artistic.txt"
cp third_party/perl/Copying "$L/Perl-GPL-1.0.txt"
cp third_party/jimtcl/LICENSE "$L/JimTcl-BSD-2.txt"
cp third_party/berry/LICENSE "$L/Berry-MIT.txt"
cp third_party/s7/LICENSE "$L/s7-0BSD.txt"
cp third_party/bgifonts/LICENSE "$L/BGI-fonts-SDL_bgi-zlib.txt"
cp third_party/oldschool-pc-fonts/LICENSE.TXT "$L/IBM-BIOS-font-VileR-CC-BY-SA-4.0.txt"
cp third_party/minijvm/java/LICENSE "$L/miniJVM-classes-GPL-2.0.txt"
cp third_party/minijvm/java/CLASSPATH_EXCEPTION "$L/miniJVM-classes-Classpath-exception.txt"
echo "$L/"
