# ZX Spectrum 48K for frank-dev

FRANK OS's ZX Spectrum emulator (rhea, `apps/source/zxspectrum`) on frank-dev's API: the
first big program built on a PC with `tools/fkcc` and run by the board. `tools/sdcard.sh`
puts it, built, in the card's `/frankdev/games/zx.elf`, and these sources in `/frankdev/src/zx`.

```
examples/zxspectrum/build.sh zx.elf                      # on the PC
tools/upload.py zx.elf /frankdev/games/zx.elf /dev/cu.usbmodemXXXX
```

Or build it on the board: copy the sources to the card (one folder, as
`/frankdev/src/zx`) with `z80core.o`, the Z80 in assembly made on the PC
(`examples/zxspectrum/build.sh zx.elf z80core.o`), open `zx.rsp` in the IDE and press
Ctrl+F9, or type `run zx.rsp [game.tap]`. gcc 2.95 takes the same list:
`gcc -O2 -o zxg.elf @zx.rsp`.

`zx.c` is the whole program in one file (it includes `main.c` and `z80_zx.c`), with no
object to link: `run zx.c [game.tap]`. TinyCC has no assembler, so this is z80-core's C
interpreter, unoptimised, and still faster than real time.

Frames a second on an M2 at 504 MHz with nothing to pace them, at the start screen (50 is
real time): `zx.elf` 467, `zx.rsp` by gcc 2.95 331 and by TinyCC 161,
`zx.c` by TinyCC 70.

On the board: `run zx.elf` for BASIC, or `run zx.elf "/ZX/TAP/m/game.tap"`: the tape is
loaded by the ROM's own `LOAD ""`, which the emulator types itself once BASIC is up.

| Key | Spectrum |
|---|---|
| letters, digits, Enter, space | the same |
| Shift / Ctrl | CAPS SHIFT / SYMBOL SHIFT |
| Backspace, arrows | DELETE, CAPS SHIFT 5-8 |
| F12 | reset |
| Esc | leave (the frame rate is printed) |

It runs at full speed (50 frames a second, paced by the beeper's sound on HDMI and the
analog output), in frank-dev's 320x240 graphics mode, the border around the 256x192 screen.

## Files

`zx.c` is the one-file build for TinyCC. `main.c` is frank-dev's host: the Z80's bus, the
screen, the keys, the beeper, the tape (through `<stdio.h>`):

| Files | What | Licence |
|---|---|---|
| `z80_core.*`, `z80_run*`, `z80_bus.h`, `z80_layout.h` | [z80-core](https://github.com/rh1tech/z80-core), the Z80 in assembly and in C | GPL-3.0-or-later |
| `z80_config.h`, `z80_zx.c`, `z80_zx.S` | its options and how it is built here | GPL-3.0-or-later |
| `zx.h` | the machine (FRANK OS, after Andre Weissflog's chips) | GPL-3.0-or-later |
| `kbd.h`, `clk.h`, `chips_common.h` | Andre Weissflog's chips | zlib/libpng |
| `zx-roms.h` | the 48K ROM (Amstrad's, freely distributable for emulators) | Amstrad's permission |
