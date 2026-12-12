#!/bin/bash
# frank-dev — the card's files (tools/sdcard.sh makes them in sdcard/) onto the
# board's card over the console, under /frankdev:
#   tools/card.sh [PORT]
# (With the card in a PC instead: copy sdcard/'s contents to its root.)
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
PORT=${1:-$(ls /dev/cu.usbmodem*01 2>/dev/null | head -1)}
PY=${FRANK_SDK:-frank-sdk}/mcp/.venv/bin/python
tools/sdcard.sh
"$PY" tools/uploaddir.py sdcard/frankdev /frankdev "$PORT" | tail -1
