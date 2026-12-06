#!/usr/bin/env python3
"""tools/download.py: a file from the board's card ("~C get PATH~").

  tools/download.py /PATH/ON/CARD LOCAL_FILE [PORT]
SPDX-License-Identifier: GPL-3.0-or-later"""
import glob
import sys
import time

import serial


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    src, dst = sys.argv[1], sys.argv[2]
    port = sys.argv[3] if len(sys.argv) > 3 else sorted(glob.glob("/dev/cu.usbmodem*"))[0]
    s = serial.Serial(port, 115200, timeout=5)
    s.reset_input_buffer()
    s.write(f"~C get {src}~".encode())
    data, size, end = bytearray(), None, time.time() + 120
    while time.time() < end:
        line = s.readline().decode(errors="replace").strip()
        if not line:
            continue
        if line.startswith("GET FAIL"):
            sys.exit(line)
        if line.startswith("GET END"):
            want = line.split()[2]
            break
        if line.startswith("GET "):
            size = int(line.split()[1])
            continue
        if size is not None:
            try:
                data += bytes.fromhex(line)
            except ValueError:
                pass            # a console line of the firmware's own
    else:
        sys.exit("download: timed out")
    total = 0
    for b in data:
        total = (total * 31 + b) & 0xFFFFFFFF
    if len(data) != size or f"{total:08x}" != want:
        sys.exit(f"download: {len(data)} of {size} bytes, sum {total:08x} not {want}")
    open(dst, "wb").write(data)
    print(f"download {src} -> {dst}: {size} bytes")


if __name__ == "__main__":
    main()
