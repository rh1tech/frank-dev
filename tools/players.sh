#!/bin/bash
# frank-dev — the players for other boards: the firmwares a program made on
# the board becomes (uf2, Make firmware) for every board and video output
# frank-dev can make one for, onto the card's /frankdev/players:
#   tools/players.sh [PORT]        build them all (build-players/), and upload if PORT
#   tools/players.sh -l            the list
# Each is a release build: the console on the UART, USB keyboards and pads on
# the native port (PS/2 too where the board has it). A board's pins and its
# video are fixed when a firmware is built; its clocks are not (the UF2 says
# them, the player sets them). players.txt lists what is there for the board's
# dialog: board, video, flash KB, CPU, PSRAM and flash MHz, name|video's name.
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
: "${PICO_SDK_PATH:=$HOME/pico/pico-sdk}"
SDK=${FRANK_SDK:-frank-sdk}
OUT=build-players/out
# board video cmake-options video's-name
MATRIX="
M1 hdmi -DFRANK_HDMI_BACKEND=pio HDMI (PIO)
M1 vga -DFRANK_VIDEO_OUT=vga;-DFRANK_VGA_BACKEND=pio VGA
M2 hdmi -DFRANK_HDMI_BACKEND=hstx HDMI
M2 hdmi-pio -DFRANK_HDMI_BACKEND=pio HDMI (PIO)
M2 vga -DFRANK_VIDEO_OUT=vga;-DFRANK_VGA_BACKEND=pio VGA
NA hdmi -DFRANK_HDMI_BACKEND=hstx HDMI
Z0 hdmi -DFRANK_HDMI_BACKEND=pio HDMI (PIO)
FZ hdmi -DFRANK_HDMI_BACKEND=hstx HDMI
FN hdmi -DFRANK_HDMI_BACKEND=hstx HDMI
OL hdmi -DFRANK_HDMI_BACKEND=hstx HDMI
"
if [ "$1" = -l ]; then echo "$MATRIX" | awk 'NF {print $1 "-" $2}'; exit 0; fi
PORT=$1
mkdir -p "$OUT"
rm -f "$OUT"/players.txt
echo "# made by tools/players.sh: board video flash-KB CPU PSRAM flash-MHz name|video" > "$OUT"/players.txt
echo "$MATRIX" | while read -r board video opts vname; do
    [ -n "$board" ] || continue
    id="$board-$video"
    B=build-players/$(echo "$id" | tr A-Z a-z)
    echo "== $id"
    cmake -S . -B "$B" -G Ninja -DFRANK_BOARD="$board" -DPICO_SDK_PATH="$PICO_SDK_PATH" -DFRANK_CONSOLE=uart \
        $(echo "$opts" | tr ';' ' ') ${FRANK_SDK:+-DFRANK_SDK=$FRANK_SDK} > "$B.log" 2>&1 || { tail -20 "$B.log"; exit 1; }
    cmake --build "$B" --target frank_player frank_player_lua >> "$B.log" 2>&1 || { grep -E "error" "$B.log" | head -20; exit 1; }
    ninja -C "$B" player/player-c.bin player/player-lua.bin >> "$B.log" 2>&1 || { tail -20 "$B.log"; exit 1; }
    cp "$B/player/player-c.bin.z" "$OUT/$id-c.z"
    cp "$B/player/player-lua.bin.z" "$OUT/$id-lua.z"
    # the board's line, from frank-sdk's boards.json
    python3 - "$SDK/boards/gen/boards.json" "$board" "$video" "$vname" >> "$OUT"/players.txt <<'PY'
import json, sys
path, board, video, vname = sys.argv[1:5]
d = json.load(open(path))
b = next(x for x in (d if isinstance(d, list) else d.get("boards", d.values())) if x.get("id") == board)
c = b.get("clocks", {})
fb = str(b.get("flash", {}).get("bytes", "4M"))
kb = int(fb[:-1]) * (1024 if fb[-1] in "Mm" else 1) if fb[-1] in "MmKk" else int(fb) // 1024
print(f"{board} {video} {kb} {c.get('cpu_mhz', 252)} {c.get('psram_mhz', 133)} {c.get('flash_mhz', 66)} {b.get('name', board)}|{vname}")
PY
done
ls -la "$OUT"
cat "$OUT"/players.txt
if [ -n "$PORT" ]; then
    "$SDK"/mcp/.venv/bin/python tools/uploaddir.py "$OUT" /frankdev/players "$PORT" | tail -1
fi
