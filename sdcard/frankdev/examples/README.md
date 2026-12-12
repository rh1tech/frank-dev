# frank-dev examples

Everything here runs on the board as it is: Enter on a file in the commander,
`run FILE [args]` on the command line, or Ctrl+F9 in the IDE. C sources are
compiled on the board by TinyCC in a fraction of a second; Lua scripts run in
Lua 5.4. `tools/sdcard.sh` puts them all into `sdcard/frankdev`, to copy to
the card (`tools/card.sh` uploads it).

## The other languages (`/frankdev/<lang>`)

`hello`, `gfx` (graphics through the board's API), `bench` (the sieve the
languages are timed with) and `error` (an error the IDE goes to) for each:
`bbcbasic/` (with `mandel`, `lines`, `sys`, `deep`, `sound`), `python/`,
`js/`, `lisp/`, `pascal/` (`graph.pas`: the BGI), `forth/`, `wren/`, `perl/`
(`modules.pl`: Perl's own modules), `tcl/`, `berry/`, `scheme/`, `asm/`,
`java/` (`Stars`, `Bench`, `Oops`; their classes made on a PC by
`java/build.sh`)
([docs/languages.md](../docs/languages.md)).

## Games (`/frankdev/games`)

| | |
|---|---|
| `tetris.c` | Falling blocks in the text mode: next piece, levels, sound. Arrows, Space drops, P pauses. |
| `snake.c` | The snake grows on apples and speeds up. Arrows steer. |
| `breakout.c` | Bat, ball and coloured bricks, with sparks, at 320x240 on two buffers. Held arrows, Space launches. |
| `zopa/` | *Dangerous Dev in the Z0PA Factory*: a platform game in the manner of Dangerous Dave 2, two levels and a boss, its art, sound effects and music all made by its C at start-up (`run zopa.rsp`, or `run zopa.rsp music 0..9` for the songs). Arrows walk, Up and Down aim, Space jumps, Ctrl shoots, Z kneels, R reloads, D on the title a demo, F the frame rate. |
| `prince.elf` | Prince of Persia, the whole game in colour with its sound ([prince/](prince/README.md): SDLPoP as frank-prince runs it, built with `fkcc` or on the board with `gcc @prince.gcc`; its files go in `/prince`). |
| `doom.elf` | DOOM, with its sound effects and OPL music ([doom/](doom/README.md): doomgeneric, built with `fkcc` or on the board with `gcc @doom.gcc`; a WAD goes in `/idtech1`). |

## Demos (`/frankdev/demos`)

| | |
|---|---|
| `fire.c` | The demoscene's fire, 320x240 in 256 colours, some 80 frames a second. |
| `plasma.c` | Summed sine waves with the palette turning, 60 frames a second. |
| `stars.c` | A flight through 900 stars at 640x480; arrows steer. |
| `clock.c` | An analog clock from the board's RTC, with a tick. |
| `matrix.c` | The digital rain, in Latin, Greek and Cyrillic. |
| `piano.c` | Two octaves on the keyboard, eight notes at once, four sounds (F1-F4). |
| `road.c` | A racing road with curves and stripes, every row from `fk_gfx_warp_h`. Left and right steer. |
| `mode7.c` | A floor in perspective that turns, by `fk_gfx_span`. Arrows move and turn. |
| `rotozoom.c` | A picture turned and zoomed (`fk_gfx_rotozoom`), Space: rippled like water (`fk_gfx_warp_v`). |

## Lua (`/frankdev/lua`)

| | |
|---|---|
| `life.lua` | Conway's Game of Life; Space: a new world, G: a glider gun. |
| `weather.lua` | `run weather.lua London`: the weather from wttr.in, over HTTPS. |

## Utilities (`/frankdev/utils`)

| | |
|---|---|
| `hexdump.c` | `run hexdump.c FILE`: a file in hex, a screen at a time. |
| `grep.lua` | `lua grep.lua PATTERN FILE...`: matching lines, the match in colour. |

## The API, one part at a time (`/frankdev/examples`)

| | |
|---|---|
| `hello.c`, `hello.lua` | The C library and Lua: printf, UTF-8, 64-bit numbers, files, the clock. |
| `fkdemo.c` | The text screen and the keys of `<fk.h>`. |
| `gfx.c`, `gfx.lua` | Every graphics mode in turn (`run gfx.c auto`). |
| `devices.c` | The clock, pads, mouse, a beep, the expansion header's GPIO, PWM, I2C, SPI. |
| `net.c`, `net.lua` | Wi-Fi status, DNS, an HTTP page, a TCP socket by hand. |
| `tape.c` | The tape input's edges and tone. |
| `music.c` | `run music.c SONG [EFFECT.wav]`: MP3, FLAC, WAV or MOD in the background, an effect over it with pan, speed and loop. |
| `media.lua` | `run media.lua PICTURE SONG [EFFECT.wav]`: a picture, music and effects from Lua. |
| `threads.c` | Three threads counting at their own pace while main waits for a key. |
| `json.c` | cJSON and tiny-regex-c, both built in. |
| `mandel.c`, `sieve.c` | Floating point and integer speed (compare `tools/fkcc -O2` builds). |
| `spin.c`, `loop.lua` | A loop that never calls the firmware: Ctrl+C still stops it. |
| `bad.c` | A compile error, for the IDE's Messages pane. |

## Bigger

`zxspectrum/`: FRANK OS's ZX Spectrum 48K emulator, built on the board from
`zx.rsp` (Ctrl+F9 in the IDE) or on a PC with `build.sh` (`/frankdev/zx.elf`).
