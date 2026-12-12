# ZX Spectrum 48K for frank-dev

FRANK OS's ZX Spectrum emulator (rhea, `apps/source/zxspectrum`) on frank-dev's API: the
first big program built on a PC with `tools/fkcc` and run by the board. `tools/sdcard.sh`
puts it, built, in the card's `/frankdev/zx` with these sources.

```
examples/zxspectrum/build.sh zx.elf                      # on the PC
tools/upload.py zx.elf /frankdev/zx/zx.elf /dev/cu.usbmodemXXXX
```

Or build it on the board, with TinyCC: copy the sources to the card (one folder, say
`/frankdev/zx`), open `zx.c` in the IDE (`edit zx.c`, or F4 on it) and press Ctrl+F9, or
type `run zx.c [game.tap]`. `zx.c` is the whole program in one file (it includes `main.c`
and `Z80.c`). TinyCC has no assembler and no fixed registers, so this build uses the C
core alone, which is all `z80_arm.S` does in its configuration anyway. Unoptimised, it
runs at about 44 frames a second, almost real time.

Or with gcc 2.95 on the board, in the same folder: `gcc -O2 -o zxg.elf @zx.rsp` (about two
and a half minutes). `Z80.c` is too big for `-O2` in the board's memory, so gcc compiles it
at `-O0` and says so; the result still runs in real time.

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

`zx.c` is the one-file build for TinyCC. `main.c` is frank-dev's host: the screen, the keys, the beeper, the tape (through
`<stdio.h>`). Everything else is the emulator as rhea has it, unchanged:

| Files | What | Licence |
|---|---|---|
| `Z80.c`, `Z80.h`, `Codes*.h`, `Tables.h` | Marat Fayzullin's Z80 core | his: free, not for commercial distribution; changes to be reported to him |
| `z80_arm.S`, `z80_arm.h`, `z80_arm_config.h` | the Thumb-2 dispatcher (FRANK OS) | GPL-3.0-or-later |
| `zx.h` | the machine (FRANK OS, after Andre Weissflog's chips) | GPL-3.0-or-later |
| `kbd.h`, `clk.h`, `chips_common.h` | Andre Weissflog's chips | zlib/libpng |
| `zx-roms.h` | the 48K ROM (Amstrad's, freely distributable for emulators) | Amstrad's permission |

The dispatcher keeps the machine's state in `r9`, so everything is built `-ffixed-r9`;
the firmware's functions preserve `r9` as every AAPCS function does.
