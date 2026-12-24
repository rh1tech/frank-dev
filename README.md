<a href="https://frank2350.com/"><img src="https://raw.githubusercontent.com/rh1tech/frank/master/.github/frank-banner.svg" alt="FRANK: small boards that run old computers and consoles. frank2350.com, rh1.tech, by Mikhail Matveev" width="100%"></a>

<p align="center"><a href="https://frank2350.com/"><b>frank2350.com</b></a> · <a href="https://frank2350.com/firmware">All firmware</a> · <a href="https://rh1.tech/">rh1.tech</a></p>

# frank-dev

A programming workstation for the FRANK RP2350 boards. It starts into a
two-panel file manager in the manner of Volkov Commander, with a Turbo
Pascal–style IDE, two C compilers that run on the board itself (TinyCC, and
gcc 2.95.3 optimising for Thumb), Lua 5.4, more languages from the card (BBC
BASIC, MicroPython, JavaScript, Lisp, Turbo Pascal, Forth, Wren, Perl, Tcl,
Berry, Scheme, Java, assembly), and one API to the whole board: the text
screen and graphics modes, sound, keys, the mouse and pads, the clock, the
network and the expansion header. Built on [frank-sdk](https://github.com/rh1tech/frank-sdk);
developed on the FRANK PGA (RP2350B, 8 MB PSRAM).

What it can do, from the card:

- browse, view, copy, move and delete files; a command line with a small shell
- edit C and Lua in the IDE and run them with Ctrl+F9 (TinyCC compiles in a
  fraction of a second)
- more languages from the card, listed in `/frankdev/lang/languages.ini` (one
  added without a new firmware): BBC BASIC, MicroPython, QuickJS (JavaScript),
  uLisp, Turbo Pascal (p2c and TinyCC; Borland's demos run), pForth, Wren,
  Perl 5, Tcl, Berry, Scheme, Java (miniJVM; javac on a PC) and Thumb
  assembly, each with the board's API, its prompt, and its errors in the IDE
  ([docs/languages.md](docs/languages.md))
- `gcc @doom.gcc`: build DOOM (89 files) or Prince of Persia on the board,
  with an optimising compiler, and play them
- run programs built on a PC (`tools/fkcc`), at full speed
- `uf2 game.c`, `uf2 game.lua`: make any program a firmware of its own (a Lua
  script with its modules), launched from the commander or written with
  picotool
- talk to the Internet through the ESP-01 (Wi-Fi, DNS, TCP, TLS, UDP, HTTP)
- run PicoMite V8's loadable programs (`.app`) as they are: the ones in
  PicoMite's releases (MicroPython, emulators, games, zip, SQLite, curl, an
  internet radio) run from the card unchanged
- show pictures (PNG, JPEG, BMP, GIF) and play music (MP3, FLAC, WAV, MOD) in
  the commander, or in the background while you work
- in programs: pictures, background music and sound effects with loops and
  pans, raster effects (a road, a Mode 7 floor, rotozoom, ripples), threads,
  JSON and regular expressions, the clock from the internet

![The commander](screenshots/commander.png)
![The IDE, with Tetris's source](screenshots/ide.png)
![gcc 2.95.3 building a program on the board, and running it](screenshots/gcc.png)
![Tetris, compiled and run from the IDE](screenshots/tetris.png)
![The plasma demo, 320x240 in 256 colours](screenshots/plasma.png)
![DOOM](screenshots/doom.png)
![Prince of Persia, built on the board with gcc](screenshots/prince.png)

## Documentation

| | |
|---|---|
| [docs/usage.md](docs/usage.md) | the commander, the shell, the IDE, projects, Lua, the network, PicoMite programs, the settings, the keys |
| [docs/programming.md](docs/programming.md) | writing programs: TinyCC and gcc on the board, programs built on a PC, the C library, the limits |
| [docs/api.md](docs/api.md) | `<fk.h>` in full, for C and for Lua |
| [docs/languages.md](docs/languages.md) | the languages on the card: BBC BASIC, Python, JavaScript, Lisp, Pascal, Forth, Wren, Perl, Tcl, Berry, Scheme, Java, assembly; adding one |
| [docs/console.md](docs/console.md) | the development console and the bench tools |
| [examples/README.md](examples/README.md) | games (Tetris to DOOM), demos, Lua scripts, utilities |

## Boards

| Board | Image | Video |
|---|---|---|
| FRANK M2 (Murmulator 2.0 pinout: FRANK, FRANK PGA, MegaFRANK, miniFRANK) | `m2_`, `m2-pio_`, `m2-vga_` | HDMI (HSTX or PIO), VGA |
| Murmulator 1.x with a Pico 2 (M1P2) | `m1_`, `m1-vga_` | HDMI (PIO), VGA |
| FRANK Next rev A | `na_` | HDMI |
| Waveshare RP2350-PiZero | `z0_` | HDMI (PIO) |
| FRANK Z0 | `fz_` | HDMI |
| FRANK Nano | `fn_` | HDMI |
| Olimex RP2350pc | `ol_` | HDMI |

The pins come from frank-sdk's board files. The FRANK PGA's extras (the
ESP-01 network module, the expansion header, the tape input, its RTC pins)
are M2's; elsewhere those calls say the part is missing (FRANK Next's tape
input is its own). On the Murmulator 1.x's 4 MB flash frank-dev takes the top
2 MB, and a launched firmware the rest.

## Installing

1. Flash the firmware: hold BOOTSEL, plug the board in and copy the image for
   it (`m2_frank-dev_A_BB.uf2` and the rest, from `./release.sh`) to the
   drive it shows (or `picotool load -x`).
2. Put the card's files on a FAT32 microSD card: `tools/sdcard.sh` makes
   them in `sdcard/` (the languages and their examples, the C and Lua examples,
   DOOM and Prince of Persia built and their sources, gcc's `cc1.elf`), laid
   out as the card's root: copy its contents there, or upload them with
   `tools/card.sh` with the board connected. (A release has the same as
   `frank-dev_A_BB_sdcard.zip`: unzip it onto the card.) Game data is not
   included: DOOM wants a WAD in `/idtech1`, Prince of Persia its files in
   `/prince` ([examples/prince](examples/prince/README.md)).
3. Boot. The commander opens on the card (`C:`; a USB stick in the host port
   is `D:`); F1 lists the keys, `HELP` the commands.

Two builds: the development build has the USB port as a console (and a PS/2
keyboard); the release build (`-uart`) takes USB keyboards and mice and has
the console on the UART.

## Building

```
git clone --recursive https://github.com/rh1tech/frank-dev
./build.sh M2          # build-m2/m2_frank-dev.uf2 (the development build)
./build.sh M2 -uart    # build-m2-uart: the release build, USB keyboards
./build.sh M2 -pio     # build-m2-pio: HDMI through PIO instead of HSTX (below)
./build.sh M2 -vga     # build-m2-vga: a VGA monitor instead of HDMI (below)
./build.sh M1 -uart    # build-m1-uart: another board (M1, M2, NA, Z0, FZ, FN, OL)
./build.sh HOST        # the desktop build (SDL2) and the unit tests
tools/gcc295/build.sh  # build-gcc295/cc1.elf: gcc 2.95.3's compiler for the card
./release.sh 0.08      # release images for every board, and the players (release/players)
```

`-pio` sends the picture through frank-sdk's PIO HDMI driver (`hdmi_pio`),
the one the boards whose HDMI pins HSTX cannot reach need (Murmulator 1.x,
the Waveshare RP2350-PiZero). It shows 640x480 only: the text and the 1, 2
and 4-bit modes in 16 colours (the font without its soft shading), 320x240 in
256; not 800x600, 640x480 at 8 bits or the 16-bit modes. Sound goes in the
HDMI data islands as with HSTX.

`-vga` drives a VGA monitor through frank-sdk's PIO VGA driver (`vga_pio`, the
board's VGA pins: two bits for each of red, green and blue, so 64 colours).
It shows 640x480: the text, 320x240 at 4, 8 and 16 bits and 640x480 at 1, 2,
4 and 8; not 800x600. A palette's colours come out at their nearest of the
64, and 16-bit pixels at theirs. There is no sound: VGA carries none.

It needs the Pico SDK (`PICO_SDK_PATH`, default `~/pico/pico-sdk`), the Arm GNU
toolchain and CMake with Ninja. `./flash.sh PGA` flashes the board named in
`~/.config/frank/bench.yaml` through the firmware's console, with no button.

## How it works

Core 1 draws the screen: the text mode renders 80x30 (640x480) or 100x37
(800x600) cells of 8x16 glyphs, UTF-8 throughout, in two fonts; graphics modes
come from a frame buffer in SRAM or, for the big ones, PSRAM, which core 1
copies ahead of the beam into a line cache. Core 0 runs everything else: the
commander, the IDE, the compilers and the programs.

A program is TinyCC's output (compiled in memory and run) or a relocatable
ELF object (`.elf`) linked when it is run; either way it binds to the firmware
by name, through one export table, so programs keep working across firmware
updates. A run is a scope: its heap, its open files, its pins and sockets, its
screen are all given back when it ends (`exit()`, Ctrl+C). A timer interrupt
stops even a loop that never calls the firmware; a fault restarts the board.

gcc 2.95.3's compiler proper (`cc1`) is itself such a program, 1.4 MB, on the
card. The `gcc` command preprocesses with TinyCC, runs `cc1` on a 256 KB stack
in PSRAM, assembles with fkas (a Thumb-1 assembler in the firmware, byte for
byte GNU as on gcc's output) and links with TinyCC. Its code runs about 85%
as fast as today's gcc's at `-O2` (DOOM's timedemo: 43 frames a second
against 50); gcc 2.95 was taught C99's declarations, unnamed struct and union
members and `#pragma pack` on the way
([third_party/gcc-2.95.3/PATCHES.md](third_party/gcc-2.95.3/PATCHES.md)).

`uf2` writes a program out as a firmware: a player (`src/player`), then the
program after it. The players are 650 KB firmwares built alongside frank-dev
with its run time and no commander, IDE or compilers: the C one with
TinyCC's linker, which links the object at every start as `run` does, and
the Lua one with Lua 5.4, which runs the script and the modules bundled with
it. frank-dev keeps both in its flash, deflated (`src/player/inflate.c`).

## Development and testing

The development build's USB console speaks frank-sdk's protocol: `~BOOT~`
restarts into BOOTSEL (`flash.sh` uses it), `~C name args~` runs a command:
`screen` dumps the text screen, `key` and `type` drive the keyboard, `put` and
`get` move files, `prog` shows a running program for a debugger
([docs/console.md](docs/console.md)). `tools/ui.py` drives the commander and
the IDE from a script and grabs HDMI frames.

`./build.sh HOST` builds the commander, the IDE and Lua for the desktop (SDL2,
a directory as the card) and runs `tests/tests.c`: the editor's document, the
highlighter, UTF-8, the settings. `tests/fkas/compare.sh` checks fkas against
GNU as, byte for byte. `tools/check-attribution.sh` (hooks in `.githooks`,
`tools/install-hooks.sh`) keeps commit messages clean.

## Credits

The firmware
- **Mikhail Matveev** ([rh1.tech](https://rh1.tech), xtreme@rh1.tech): frank-dev:
  the commander, the IDE, the shell, the API and the run-time, the video and
  input layers, the network, the gcc 2.95.3 port to the board and its changes
  (C99 declarations, unnamed members, the ABI), fkas, the DOOM and Prince of
  Persia ports and the examples. Sister projects:
  [frank-sdk](https://github.com/rh1tech/frank-sdk),
  [frank-diablo](https://github.com/rh1tech/frank-diablo),
  [frank-quake2](https://github.com/rh1tech/frank-quake2).

Compilers and languages
- **Fabrice Bellard** and the TinyCC contributors:
  [TinyCC](https://bellard.org/tcc/) 0.9.27; **Erlend J. Sveen**: its Thumb-2
  code generator; **DnCraptor**: [pico-mm](https://github.com/DnCraptor/pico-mm)
  (a fork of PicoMite), where this TinyCC and the design of its host on the
  RP2350 come from
- **The Free Software Foundation** and the GCC contributors:
  [GCC](https://gcc.gnu.org) 2.95.3
- **Roberto Ierusalimschy, Waldemar Celes, Luiz Henrique de Figueiredo**
  (PUC-Rio): [Lua](https://www.lua.org) 5.4

PicoMite
- **Peter Mather**: PicoMite V8's loadable programs: their file format and
  services (`loader/pmimg.h`) and their SDK (`tools/sdk`), MIT, in
  `third_party/picomite`
- **Geoff Graham** and **Peter Mather**: [PicoMite](https://github.com/UKTailwind/PicoMite)
  and MMBasic, whose V8 features frank-dev's loader and services, raster
  effects, sound effects, threads and NTP are written after (no MMBasic code is
  used)

Libraries
- **Sean Barrett**: [stb_image](https://github.com/nothings/stb); **Rich
  Geldreich**: [picojpeg](https://github.com/richgel999/picojpeg); **David
  Reid**: [dr_mp3, dr_flac, dr_wav](https://github.com/mackron/dr_libs);
  **Jean-François Del Nero**: [HxCMod](https://github.com/jfdelnero/HxCModPlayer);
  **Dave Gamble**: [cJSON](https://github.com/DaveGamble/cJSON); **kokke**:
  [tiny-regex-c](https://github.com/kokke/tiny-regex-c); **Howard Hinnant**:
  the civil-date algorithm

Fonts
- **Dimitar Zhekov**: [Terminus](https://terminus-font.sourceforge.net)
- **Carrois Apostrophe and Mozilla**: Fira Mono
- the IBM VGA glyphs as [frank-linux](https://github.com/rh1tech/frank-linux)'s
  console has them

Board code
- [frank-sdk](https://github.com/rh1tech/frank-sdk): the board files, clocks,
  PSRAM, the console, recovery, HDMI and its sound, I2S, the microSD, PS/2 and
  USB input, the RTC; its own credits are in its README
- **Raspberry Pi Ltd**: the [Pico SDK](https://github.com/raspberrypi/pico-sdk)
- frank-ecat (the console's commands), frank-dos (the card uploads),
  frank-test (the ESP-01's UART), frank-netcard (the network module's firmware)

The examples
- DOOM: **id Software**, **Simon Howard** and the
  [Chocolate Doom](https://www.chocolate-doom.org) contributors, **ozkl**
  ([doomgeneric](https://github.com/ozkl/doomgeneric)); the OPL music:
  **Mitsutaka Okazaki** ([emu8950](https://github.com/digital-sound-antiques/emu8950))
  and **Graham Sanderson** ([rp2040-doom](https://github.com/kilograham/rp2040-doom))
- Prince of Persia: **Jordan Mechner**; **David Nagy (NagyD)** and the
  [SDLPoP](https://github.com/NagyD/SDLPoP) contributors; frank-prince's board
  port ([frank-prince](https://github.com/rh1tech/frank-prince)); **Sean
  Barrett**: stb_image and stb_vorbis
- The ZX Spectrum: [z80-core](https://github.com/rh1tech/z80-core) (the Z80),
  **Andre Weissflog** ([chips](https://github.com/floooh/chips)), FRANK OS

## Licences

`THIRD-PARTY.md` lists what is built into the firmware, with its licence;
`./release.sh` puts it and the licence texts beside the release images.

- frank-dev's own code is **GPL-3.0-or-later** (`LICENSE`).
- `third_party/tcc`: TinyCC, **LGPL-2.1-or-later** (`third_party/tcc/COPYING`);
  what changed: `third_party/tcc/PATCHES.md`.
- `third_party/gcc-2.95.3`: gcc's compiler proper, **GPL-2.0-or-later**
  (`third_party/gcc-2.95.3/COPYING`), run as a program from the card; what
  changed: `third_party/gcc-2.95.3/PATCHES.md`. `tools/gcc295` (its port) is
  GPL-2.0-or-later too.
- `third_party/lua`: Lua 5.4, **MIT**.
- `third_party/picomite`: PicoMite's loader header and SDK, **MIT** (`third_party/picomite/LICENSE`).
- `third_party/media`: stb_image, picojpeg, dr_mp3, dr_flac, dr_wav, HxCMod, **public domain**
  (or MIT/MIT-0 where they offer both); `third_party/cjson`: **MIT**; `third_party/regex`: **public domain**.
- `fonts/`: Terminus and Fira Mono, **SIL Open Font License 1.1** (`fonts/OFL-*.txt`).
- `frank-sdk` (the submodule): MIT; its third-party code keeps its own licences.
- The examples keep their sources' licences: DOOM GPL-2.0-or-later
  (`examples/doom/LICENSE`), Prince of Persia GPL-3.0-or-later, the ZX
  Spectrum's parts as `examples/zxspectrum/README.md` lists them.
- Game data (DOOM's WADs, Prince of Persia's files) is not included.
