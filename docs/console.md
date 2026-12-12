# The development console and the bench tools

The development build (`./build.sh M2`) has the board's USB port as a serial
console (USB CDC). It speaks frank-sdk's protocol, so the bench tools work
with no buttons pressed: frames start with `~` and end with `~`.

| Frame | |
|---|---|
| `~BOOT~` | restart into the USB bootloader (BOOTSEL); `flash.sh` sends it, then `picotool load -x` |
| `~RST~` | restart |
| `~C help~` | the commands |
| `~C name args~` | run a command; its output ends with `OK name` |

The release build (`-uart`) has the console on the UART instead, the USB port
taking keyboards and mice.

## Commands

| Command | |
|---|---|
| `screen` | the text screen as UTF-8 text, between `SCREEN WxH` and `END SCREEN` |
| `key NAME...` | keys typed: `enter esc tab f1`..`f12 up down left right`, `c-s` (Ctrl), `a-x` (Alt), `s-up` (Shift), `w-f12` (Win: Setup), a letter |
| `type TEXT` | text typed (UTF-8; `\r` is Enter, `\t` Tab); lines are cut at about 60 characters. Typed keys reach the held-key queue one at a time (60 ms down, 40 ms apart), as fingers would, for programs that scan held keys (emulators) |
| `put PATH SIZE` | a file to the card: then SIZE raw bytes, a `+` from the board after every 512 (`tools/upload.py`); the path may have spaces (the size is the last word) |
| `get PATH` | a file from the card as hex lines (`tools/download.py`) |
| `mode 640 \| 800` | the resolution |
| `gfx` | the graphics mode, and PSRAM rows not ready in time |
| `net` | the network module, the Wi-Fi, the address, the link's speed |
| `crash [fault\|panic]` | crash on purpose: the blue screen, then the board restarts |
| `keys` | the keyboard as far as the input driver knows (USB, PS/2 once it sent anything, or none seen), the last events |
| `prog` | the running program: its code's addresses (for gdb's `add-symbol-file`), the stack it took, where the loader's time went, the guard's ticks (and how many found the program's own code) |
| `bootinfo`, `mem` | frank-sdk's: why the board last restarted (a fault, the watchdog), the heaps |
| `sd`, `usb [eject]` | frank-sdk's: the card; the USB stick (drive `D:`, release build only): state, free space, the root, or unmount it |

## Tools

| | |
|---|---|
| `./flash.sh PGA [image.uf2]` | flash the board named in `~/.config/frank/bench.yaml`: `~BOOT~`, then picotool by serial |
| `tools/ui.py STEP...` | drive the board from a script: `k:NAMES` keys, `t:TEXT` text, `w:SECONDS` wait, `s` print the screen, `p:FILE.png` grab an HDMI frame (needs a capture device) |
| `tools/upload.py FILE /PATH PORT` | a file to the card |
| `tools/uploaddir.py DIR /PATH PORT [--skip NAME]` | a directory tree to the card |
| `tools/download.py /PATH FILE PORT` | a file from the card |
| `tools/card.sh [PORT]` | the card's files (`tools/sdcard.sh` makes them in `sdcard/`) to the card |
| `tools/fkcc` | build a program on a PC ([programming.md](programming.md)) |
| `tools/gcc295/build.sh` | build `cc1.elf`, gcc 2.95.3's compiler for the card |
| `tools/gcc295/parser.sh` | regenerate gcc's C parser from `c-parse.in` (bison 1.875, in a container) |
| `tests/fkas/compare.sh FKAS FILE.s...` | fkas against GNU as on gcc 2.95's assembly |

## Debugging with SWD

A Debug Probe on the board's SWD pins and openocd (`interface/cmsis-dap.cfg`,
`target/rp2350.cfg`) can look at a hung board. Halt, read and resume in one
session, so that no core stays halted:

```
openocd -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c init \
    -c "targets rp2350.cm0" -c halt -c "reg pc" -c "reg lr" \
    -c "targets rp2350.cm1" -c halt -c "reg pc" -c resume -c exit
```

For a program, `prog` gives the address of its code; gdb with
`add-symbol-file prog.elf -s .text ADDR` then knows its functions. A gdb
session must end with the breakpoints deleted and the core resumed
(`delete`, `detach`); a core left halted stops the picture and the console,
and frank-sdk's stall watcher restarts the board.
