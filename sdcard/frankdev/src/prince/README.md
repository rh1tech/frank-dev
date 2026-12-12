# Prince of Persia for frank-dev

Jordan Mechner's Prince of Persia (1989), in SDLPoP (David Nagy's open-source
port of the DOS game) as frank-prince runs it on the FRANK boards, built as a
frank-dev program: `run /frankdev/games/prince.elf`. Full colour at 320x200,
with its sound.

```
examples/prince/build.sh prince.elf         # on the PC, with tools/fkcc
tools/upload.py prince.elf /frankdev/games/prince.elf PORT
```

Or on the board itself, with gcc 2.95.3: in this directory (`tools/card.sh`
puts it at `/frankdev/src/prince`), `gcc @prince.gcc` builds `prince.elf` in
about five minutes (`setjmp` and `longjmp` come from the firmware there,
from `port/setjmp.S` in the PC build).

The game's files are not here: they are frank-prince's
[`sdcard/prince.zip`](https://github.com/rh1tech/frank-prince/raw/main/sdcard/prince.zip).
Unpack it and copy its `prince` folder to the card's root, `/prince`
(`tools/uploaddir.py prince /prince PORT` does it over the console, without a
card reader; leave out `midi_cache`, 62 MB of music already rendered: the game
renders the music itself without it).

| Keys | |
|---|---|
| Arrows | run, jump (Up), crouch (Down) |
| Shift | careful steps, grab a ledge, drink, pick up the sword |
| Ctrl+A | restart the level |
| Ctrl+Q | the end; Ctrl+C ends it too |

## What is here

| | | Licence |
|---|---|---|
| `pop/` | SDLPoP, with frank-prince's changes for a board with no SDL (`POP_RP2350`), as frank-prince has it | GPL-3.0-or-later |
| `port/` | frank-prince's SDL subset (`SDL_port.c`, `SDL2/`), stb_image | GPL-3.0-or-later; stb: public domain or MIT |
| `shim/`, `glue.c`, `port/setjmp.S` | frank-prince's board (its HDMI frame and palette fades, PSRAM allocator, SD card, PS/2 keyboard, I2S audio) on frank-dev's `<fk.h>` | GPL-3.0-or-later |

The board's headers frank-prince includes are `shim/`'s, and `glue.c` is
their code. Changes to `pop/` and `port/`, each marked `frank-dev`:

- `pop/types.h`: flexible array members written `[0]` (gcc 2.95's spelling)
- `port/SDL_port.c`: the byte swaps in plain C; a PNG's temporary 32-bit
  surface comes from the heap (SRAM mode), so that freeing it gives it back:
  in the bump allocator every picture loaded left 4 bytes a pixel behind, and
  the intro and the demo ran out of memory after some two minutes The program is 360 KB and
takes 6 MB of the board's PSRAM for the game's own allocator (frank-prince's:
a bump allocator with scratch buffers), the screen in SRAM.
