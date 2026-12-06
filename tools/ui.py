#!/usr/bin/env python3
"""tools/ui.py: drive frank-dev on the bench board and look at it.

  tools/ui.py [-b BOARD] STEP...

Steps, run in order:
  k:NAMES      keys (space separated: f5 c-o enter esc down a-x ...)
  t:TEXT       text typed (\\r is Enter)
  w:SECONDS    wait
  s            print the text screen
  p:FILE.png   grab one HDMI frame
Runs with frank-sdk's venv python (it imports frank_mcp.bench for the frame).
SPDX-License-Identifier: GPL-3.0-or-later"""
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SDK = os.environ.get("FRANK_SDK", os.path.join(HERE, "..", "frank-sdk"))
FRANK = os.path.join(SDK, "mcp", ".venv", "bin", "frank")
sys.path.insert(0, os.path.join(SDK, "mcp"))


def cmd(board, line):
    r = subprocess.run([FRANK, "cmd", board, line], capture_output=True, text=True, timeout=60)
    return r.stdout


def main():
    args = sys.argv[1:]
    board = "PGA"
    if args[:1] == ["-b"]:
        board, args = args[1], args[2:]
    for step in args:
        kind, _, arg = step.partition(":")
        if kind == "k":
            cmd(board, "key " + arg)
            time.sleep(0.25)
        elif kind == "t":
            cmd(board, "type " + arg)
            time.sleep(0.25)
        elif kind == "w":
            time.sleep(float(arg))
        elif kind == "s":
            out = cmd(board, "screen")
            lines = out.splitlines()
            if "SCREEN" in out:
                lines = lines[lines.index(next(l for l in lines if l.startswith("SCREEN"))) + 1:]
                lines = lines[:lines.index("END SCREEN")] if "END SCREEN" in lines else lines
            print("\n".join(lines))
        elif kind == "p":
            from frank_mcp import bench
            print(bench.grab_frame(arg))
        else:
            sys.exit(f"unknown step {step}")


if __name__ == "__main__":
    main()
