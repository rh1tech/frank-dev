# DOOM

DOOM on frank-dev: [doomgeneric](https://github.com/ozkl/doomgeneric) (ozkl's
Chocolate Doom made easy to port) on `<fk.h>`, in 320x240 at 256 colours, with
its sound effects and its OPL music.

```
run /frankdev/games/doom.elf [-iwad /idtech1/DOOM2.WAD] [-timedemo demo1] [-nosound]
```

The IWAD is `/idtech1/DOOM.WAD` unless `-iwad` names another (DOOM 2, the
shareware DOOM1.WAD, Freedoom). The WADs are not included.

## Building

On a PC, with today's gcc: `examples/doom/build.sh doom.elf` (`tools/fkcc`).

On the board, with gcc 2.95.3: in this directory (`tools/card.sh` puts it at
`/frankdev/src/doom`), `gcc @doom.gcc`, then `run doom.elf`. The 89 files take
under ten minutes; the timedemo runs at 43 frames a second (50 for the PC
build).

## Keys

| Key | |
|---|---|
| arrows | move and turn |
| Ctrl | fire |
| Space | use (doors, switches) |
| Shift | run |
| Alt | strafe with the arrows; `,` and `.` strafe |
| 1-7 | weapons |
| Tab | the map |
| Esc | the menu |
| F1-F12 | the game's (help, save, load, ...) |
| Ctrl+C | quit to the commander |

## Files

| | | Licence |
|---|---|---|
| `dg/` | doomgeneric: Chocolate Doom's game, unchanged except as below | GPL-2.0-or-later |
| `snd/` | the music: Chocolate Doom's `i_oplmusic.c` and `midifile.c`, rp2040-doom's OPL library (`opl_api.c`, `opl_queue.c`) and emu8950, the OPL2 emulator | GPL-2.0-or-later; emu8950 MIT |
| `snd/opl_fk.c` | the OPL driver for frank-dev (after Chocolate Doom's SDL one) | GPL-2.0-or-later |
| `i_fksound.c` | the sound effects (8 channels mixed with the music) and the pump to `fk_audio` | GPL-2.0-or-later |
| `doomgeneric_fk.c` | the screen, the keys, the time | GPL-2.0-or-later |
| `shim/doom_libc.h` | what the C library lacks, included before every file | GPL-2.0-or-later |
| `doom.gcc`, `build.sh` | the builds | |

Changes to upstream files, each marked `frank-dev`:

- `dg/i_sound.c`: no SDL_mixer; the music module's `Init` is called
- `dg/i_timer.c`: `I_GetTime` in 64 bits (it wrapped after 122 seconds)
- `dg/i_video.c`, `dg/i_system.c`: C89 declarations; the zone takes 4 to 5 MB
- `snd/i_oplmusic.c`, `snd/opl_queue.c`, `snd/midifile.c`: the tempo change in
  integers, no environment, byte swaps in plain C
- `snd/emu8950.c`, `snd/emu8950.h`, `snd/slot_render.h`: C89 declarations;
  the slot's fields in `slot_render_fields.h` instead of an unnamed member

## Credits

id Software (DOOM, 1993); Simon Howard and the Chocolate Doom contributors;
ozkl (doomgeneric); Mitsutaka Okazaki (emu8950); Graham Sanderson
(rp2040-doom's OPL library).
