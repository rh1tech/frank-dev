#!/bin/bash
# frank-dev — release images for every board: ./release.sh [A.BB]
# Output: release/<board>_frank-dev_A_BB.uf2 (console on the UART: the native USB is the host),
#         release/licences/ (THIRD-PARTY.md and the licence texts it names)
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
[ -n "$1" ] && echo "$1" > version.txt
V=$(tr -d '[:space:]' < version.txt); V=${V//./_}
mkdir -p release
for b in M2; do
    ./build.sh "$b" -clean -uart >/dev/null
    l=$(echo "$b" | tr A-Z a-z)
    cp "build-$l-uart/${l}_frank-dev.uf2" "release/${l}_frank-dev_$V.uf2"
    echo "release/${l}_frank-dev_$V.uf2"
done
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
echo "$L/"
