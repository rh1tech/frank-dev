# Using frank-dev

## The commander

The board starts into two panels in the manner of Volkov Commander, on the
microSD card, with a command line under them. The card is drive `C:`; a USB
stick (FAT32 or exFAT) on the USB host port is drive `D:` ([below](#drives)).

| Key | |
|---|---|
| Tab | the other panel |
| Enter | open a directory; run a `.c`, `.rsp`, `.lua`, `.elf` or a PicoMite `.app` ([below](#picomite-programs-app)); show a picture; play a sound file |
| Ins, keypad + - * | select; select or unselect by a mask; invert |
| F1 | help |
| F3 | view a file (text or hex), a picture (PNG, JPEG, BMP, GIF, TGA: full screen, PgUp/PgDn the folder's others, Esc back) or a sound file (MP3, FLAC, WAV, MOD: Space pauses, the arrows seek, + - the volume, Tab leaves it playing in the background, Esc stops) |
| F4 | edit it in the IDE |
| F5 | copy (files and directories, to the other panel) |
| F6 | rename or move |
| F7 | make a directory |
| F8 | delete (directories with everything in them) |
| F9 | the menu: sort, hidden files, the resolution (640x480 or 800x600), the font, the RU/EN keys, the network, the audio output and volume |
| F10 | restart |
| Ctrl+O | the user screen (what programs printed) |
| Ctrl+R | read the directory again |
| Ctrl+F3 .. Ctrl+F6 | sort by name, extension, time, size |
| Ctrl+Enter | the name under the cursor to the command line |
| Ctrl+E, Ctrl+X | the command history |
| Alt+letter | jump to a name |
| Alt+F1, Alt+F2 | the drive of the left, the right panel: `C:` the card, `D:` the USB stick; and unmounting the stick |
| Win+F12 | Setup, from anywhere ([below](#setup-winf12)) |

The current keyboard layout (EN or RU) shows at the end of the command line;
Alt+Shift switches it (Ctrl+Shift or Alt+Space in the settings).

## The shell

The command line takes these, as do scripts of the console:

| Command | |
|---|---|
| `cd [dir]`, `cd..` | the directory |
| `c:`, `d:` | the drive (`D:` is the USB stick) |
| `umount` (`eject`) | unmount the USB stick, so it can be pulled out |
| `dir [path]` (`ls`) | list files |
| `type file` (`cat`) | show a text file |
| `view file` | the viewer (pictures and sound files too) |
| `play [file \| pause \| go \| stop]` | a sound file in the background (MP3, FLAC, WAV, MOD); `play` alone: what plays |
| `copy src dst` (`cp`) | copy files and directories |
| `move src dst` (`mv`, `ren`) | move or rename |
| `del path...` (`rm`) | delete, directories with everything in them |
| `md dir`, `rd dir` | make, remove a directory |
| `edit [file]` | the IDE |
| `run file [args]` | run a C source (compiled in memory by TinyCC), a project (`.rsp`), a Lua script, an object (`.elf`, `.o`) or a PicoMite program (`.app`) |
| `tcc ...` | TinyCC's own command line (`tcc -c x.c`, `tcc -o x.elf a.c b.c`) |
| `gcc ...` | gcc 2.95.3 ([programming.md](programming.md)) |
| `uf2 file [-o x.uf2] [-b board] [-c cpu] [-p psram] [-f flash]` | a C source, a project, an object or a Lua script as a firmware of its own, for this board or another (`uf2 -l` lists them; [below](#a-program-as-a-firmware)) |
| `lua [file]` | Lua: a script, or a prompt (`=expr` prints, Ctrl+Z leaves) |
| `lang` | the languages on the card ([languages.md](languages.md)); `python [file]`, `basic [file]`... runs one |
| `net [scan \| join SSID PASSWORD \| off \| dns HOST \| get URL [FILE]]` | the network |
| `font [vga \| terminus]` | the screen's font |
| `mode 640 \| 800` | the resolution |
| `mem`, `ver`, `date [Y-M-D]`, `time [h:m:s]`, `cls`, `echo` | |
| `tz [+3 \| -5:30]` | the time zone (kept in the settings) |
| `ntp [on \| off]` | the clock from the internet now; `on`: at every boot too |
| `restart`, `bootsel` | restart the board, or into its USB bootloader |

`HELP` lists them on the board.

## Drives

The card is `C:`. A USB stick in the USB host port (the release build's
native port, through the hub with the keyboard) is `D:` as soon as it is
plugged in: the other panel opens on it. FAT32 and exFAT are read and
written; copying and moving work between the drives (a move to the other
drive copies, then deletes). Paths go by drive letter the DOS way:
`D:\SRC\X.C`, `copy x.c d:`.

Before pulling the stick out, unmount it: Alt+F1 or Alt+F2, *Unmount the
stick*; F9, *Unmount the USB stick*; or `umount` on the command line. The
stick is then left alone until it is plugged in again. A stick pulled
without that is noticed too, and the panels on it return to the card; what
was written is on the stick, as FatFs writes through, but a file open at that
moment is lost.

On the console: `~C usb~` says what the stick is and lists its root, `~C usb
eject~` unmounts it. The development build (the USB console) has no USB
host, so no `D:` there.

## The IDE

F4 in the commander, or `edit file.c`, opens the IDE in the manner of Turbo
Pascal: a menu bar (F10 or Alt+letter) and up to nine files in overlapping
windows, with C and Lua highlighting (and the other languages', from `languages.ini`).
Each time it opens afresh, with that file alone: leaving it (Alt+X) asks about
changed files and closes them all; the clipboard stays.

| Key | |
|---|---|
| F2, F3 | save, open |
| F6, Alt+0, F5, Alt+F3 | the next window, the list of windows, zoom, close |
| Shift+arrows | select |
| Ctrl+C, Ctrl+X, Ctrl+V (Ctrl+Ins, Shift+Del, Shift+Ins) | copy, cut, paste |
| Ctrl+Z, Ctrl+Shift+Z | undo, redo |
| Ctrl+Y | delete the line |
| Ctrl+F, Ctrl+H, Ctrl+L | find, replace, again |
| Ctrl+G | go to a line |
| Ctrl+F9 | compile and run (C with TinyCC, or a Lua script); back after a key |
| Alt+F9, F9 | compile to an `.o`, link to an `.elf` |
| Compile, Make firmware (UF2) | the program as a firmware of its own, for this board or another (its video output, its clocks), then launch it if it is this board's |
| Alt+F5 | the user screen |

Compiler errors go to a Messages pane; Enter on one jumps to its line. The
Window menu tiles and cascades.

## Projects

A response file (`.rsp`) lists a program's sources and options, any number to
a line, `#` starting a comment:

```
# the ZX Spectrum, built on the board
-DEXECZ80=1 -DLSB_FIRST=1
main.c
Z80.c
```

`run game.rsp`, Enter on it, or Ctrl+F9 on it in the IDE compiles them
together with TinyCC and runs the program; F9 links them into an `.elf`. In
the IDE, Compile, Primary file makes Ctrl+F9 and F9 use a project whatever
window is open. gcc has response files of its own (`gcc @doom.gcc`).

## Lua

`run script.lua`, Enter on it, Ctrl+F9 in the IDE (errors go to Messages, with
the line), or `lua` alone for a prompt. Lua 5.4, unmodified; `io`, `os` and
`print` are the board's (files on the card, the RTC, the screen), and `fk` is
the API ([api.md](api.md)). Ctrl+C stops any loop.

## Other languages

BBC BASIC, MicroPython, QuickJS, uLisp, Turbo Pascal, pForth, Wren, Perl,
Tcl, Berry, Scheme, Java and Thumb assembly run from the card, as `run file`,
Enter on it, Ctrl+F9 in the IDE, or their commands (`basic`, `python`, `js`,
`lisp`, `pascal`, `forth`, `wren`, `perl`, `tcl`, `berry`, `scheme`, `java`,
`asm`; alone: the prompt; Java's classes are compiled on a PC). `lang` lists them. [languages.md](languages.md) has each one, and how to
add another.

## The network

The ESP-01 runs frank-netcard. F9, Network scans and joins; the network is
kept in the settings and joined at every boot. On the command line: `net`
(the status), `net scan`, `net join SSID PASSWORD`, `net off`, `net dns HOST`,
`net get URL [FILE]`. Programs get Wi-Fi, DNS, four sockets (TCP, TLS, UDP)
and an HTTP GET ([api.md](api.md)).

Once the module answers, the link goes from 115200 to 921600 baud
(frank-netcard's `AT+BAUD`), about 90 KB/s: enough for a 128 kbit/s radio
stream; after a warm restart the firmware finds the module at either speed.
`ntp` sets the clock from `pool.ntp.org` in the time zone of `tz`.

## PicoMite programs (`.app`)

PicoMite V8 runs programs written in C from its PSRAM, `RUN "name.app"`, with
the firmware's services through a table (`loader/pmimg.h`, MIT). frank-dev
loads the same files and gives them the same services, so its programs run
here as they are: Enter on one, or `run name.app [args]`.

PicoMite's own programs come built with its releases: `PicoMite_Programs-<version>.zip`
on [PicoMite's releases page](https://github.com/UKTailwind/PicoMite/releases)
(MicroPython, the C64, ZX Spectrum, NES and BBC Micro emulators, CP/M, DOOM,
Heretic, Hexen, ScummVM, zip, unzip, gzip, tar, SQLite, curl, an internet
radio). Unzip it onto the card: each program goes in its folder with the files
it wants beside it, as PicoMite's App User Guide says; A: and B: in that guide
are the card here. Most leave with Ctrl+Alt+End (Ctrl+C is often a key of the
machine they are), MicroPython with `import machine` and `machine.reset()`,
the others with Ctrl+C or their own key.

What a program sees: A:, B: and C: are the card, D: the USB stick; MODE 1
(640x480, 2 colours), 2 (320x240, 16), 3 (640x480, 16), 4 (320x240, RGB555)
and 5 (320x240, 256), in the PicoMite's pixel order; the keyboard as held
keys or a USB report, the NES pad as a gamepad, the mouse; 16-bit stereo at
44.1 kHz; the expansion header's pins, I2C and SPI; the network's TCP and UDP
(no listening sockets: the module only dials out). It runs in thread mode on
its own stack, as on the PicoMite, with Ctrl+C reported by its `poll()`; if it
stops calling that, Ctrl+Break, then again after 2 s, ends it all the same.
Not there: COM ports, analog inputs, USER modules. Writing one:
[programming.md](programming.md#picomite-programs).

## Setup (Win+F12)

Win+F12 opens Setup from anywhere: the commander, the IDE, a dialog, or a
running program, text or graphics. Over a program the program stops while
Setup is open and goes on where it was when Setup closes. Win+F12 again or
Esc closes it.

Up and Down choose a row; Left and Right change it; Enter acts on the rows
that do something. Changes apply at once and are saved when Setup closes.

| Row | |
|---|---|
| Screen | 640x480 or 800x600, applied when Setup closes (not over a program's graphics) |
| Font | VGA or Terminus |
| Sound output | automatic, I2S DAC, PWM, HDMI only |
| Volume | 0 to 100, in steps of 5 |
| RU/EN keys | Alt+Shift, Ctrl+Shift or Alt+Space |
| Hidden files | the commander shows or hides them |
| Tab width, Tab inserts, Autoindent | the editor |
| Boot screens | the two BIOS screens at power-on, or straight to the commander |
| Network | the Wi-Fi: Enter scans and joins, or leaves |
| Clock | the date and time: Enter sets them |
| USB stick | Enter unmounts it |
| Restart | the board, or into BOOTSEL (Left and Right choose) |

Over a program's 320x240 screen the rows scroll and the network, clock
and restart questions are not asked: restarting takes Enter twice there.
F9, *Setup...* opens it too.

## The boot screens

At power-on two screens in the manner of an old AMIBIOS: the self test
(the parts as they come up, the memory counted) and the system
configuration table. Any key skips them; Win+F12 during them opens Setup.
*Boot screens* in Setup, or `welcome = no` below, turns them off.

## Launching firmware (UF2)

Enter on a `.uf2` file in the commander, or `run game.uf2` on the command
line, starts another firmware for the board, as frank-kickstart does: the
UF2s it keeps in `\kickstart` work as they are. frank-dev checks the file
(an RP2040 or RISC-V image, or one too big, is refused; a name that speaks of
another board, such as `_m1_` on the M2, asks again), asks before writing it,
writes it into the flash with a progress bar and starts it. Writing a file
again only writes the sectors that changed ("Checking the flash..." until one
does); the same file, unchanged (its size and date, and its first sector
against the one kept), is started at once without being read again.

frank-dev stays in the flash. At every power-on or reset it shows its first
boot screen with "*game.uf2* starts in 4 seconds" over it, then starts the
firmware. A key there brings frank-dev up instead, and the firmware is not
started at power-on any more (`start = no` in the settings) until it is
launched again.

frank-dev keeps the top 2 MB of the 16 MB flash; a launched firmware gets
the rest (almost 14 MB). Flashing frank-dev itself (picotool, BOOTSEL)
forgets the launched firmware. A firmware that writes the flash near its top
(frank-ecat's data at `0x10F00000`, frank-quake2's assets, frank-manul's and
frank-test's settings) would overwrite frank-dev: `frank-kickstart/docs/FIRMWARE.md`
lists which do.

## A program as a firmware

`uf2 game.c` on the command line, or Make firmware (UF2) in the IDE's Compile
menu, turns a program into a firmware of its own, `game.uf2`, next to the
source. It takes a C source, a project (`.rsp`), an object (`.elf`, `.o`,
from TinyCC, gcc or `tools/fkcc`) or a Lua script, and is done in about a
second.

The UF2 is a player, a small firmware built with frank-dev, with the
program after it. There are two: the C player, which links the program with
TinyCC at every start, and the Lua player, which has Lua 5.4 and no TinyCC.
Both have frank-dev's run time (the screen and graphics, sound, keys, the
card, the network, Setup on Win+F12, the blue screen) and no commander, IDE
or compilers. At every start a player shows the program's name for 3
seconds, while USB keyboards and mice come up, then runs the program. Files
are found in the directory the program was made in. When the program ends,
Enter runs it again, and Esc returns to frank-dev or restarts the board.

A Lua script takes its modules along. `uf2` follows every `require "name"`
with a fixed name, in the script and in the modules it finds, and bundles
each module found where `require` would look on the board: next to the
script (`name.lua`, `name/init.lua`, dots as directories), then in
`/frankdev/lua`. It lists what it took ("2 modules: util, game.board").
Lua's own libraries and `fk` are built in; a module required by a name made
at run time is not seen, and is looked for on the card then. Bundled
modules come first: the card's copies are not needed. Errors name the
module's file and line, as in frank-dev.

frank-dev launches it like any other UF2 (`run game.uf2`, Enter on it); Esc
at the end then brings frank-dev's commander back without the countdown, and
the program still starts at the next power-on. Written with picotool or the
BOOTSEL drive instead, it is the board's only firmware. A player takes
about 650 KB of the flash; frank-dev carries both compressed, in 680 KB. The
settings are frank-dev's (`settings.ini`), so the screen and the sound
output are as frank-dev has them. `tools/mkuf2.py` does the same on a PC
from an object, or moves a program in a UF2 onto a newer player.

### For another board

Make firmware first asks which board the firmware is for: this board, or
any whose players are on the card, in `/frankdev/players`. Then it asks for
the video output, and the clocks:

| | |
|---|---|
| Board | M1 (Murmulator 1, Pico 2), M2, NA (FRANK Next), Z0 (Waveshare PiZero), FZ (FRANK Z0), FN (FRANK Nano), OL (Olimex RP2350pc) |
| Output | HDMI (through the HSTX or through PIO, as the board has it), VGA where the board has a ladder (M1, M2) |
| CPU | 252, 378 or 504 MHz: the video's clocks divide all three; the core's voltage goes with it (1.1, 1.5, 1.65 V) |
| PSRAM, flash | at most this fast; each board's best is offered first |

A board and its video output are fixed when a firmware is built, so each pair
is a player of its own; the clocks are written into the UF2 and set by the
player as it starts, before the screen and the rest. The last choice is
offered again (`settings.ini`, `[uf2]`). A firmware for another board is
named after it, `game-m1-vga.uf2`, and is written to that board through its
BOOTSEL drive or picotool. On the command line: `uf2 -l` lists the boards,
`uf2 game.c -b M1-vga -c 378 -p 133` makes one.

The players for other boards are release builds: the console on the UART,
USB keyboards, mice and pads on the native port, PS/2 too where the board has
one. Boards without the PGA's extras have no network module, expansion header
or tape input there: those calls say so. `tools/players.sh PORT` builds them
all on a PC (in `build-players/`) and puts them on the card with their list,
`players.txt`; about 7 MB.

## When it crashes

A crash of the firmware, or of a program that takes the board down with
it, shows a blue screen: where it happened (the address, and frank-dev, the
program running or RAM), what it was in words (a bus error at an address,
an invalid instruction, a stack overflow, a division by zero, or a fatal
error's message such as "Out of memory"), and the registers. The sound
stops. The board restarts by itself after 10 seconds, or at RESET, and
`bootinfo` on the console tells it again. A crash is not a hang: no safe
mode after it. The same crash at every boot still ends in BOOTSEL (the boot
guard, after three).

## The settings

`/.config/frankdev/settings.ini`, written by Setup and the menus and fine to
edit by hand (`;` starts a comment, unknown keys are ignored):

```ini
[screen]
resolution = 640        ; 640 (640x480, 80x30) or 800 (800x600, 100x37)
font = vga              ; vga (frank-linux's) or terminus (smooth)

[keyboard]
switch = alt+shift      ; RU/EN: alt+shift, ctrl+shift or alt+space

[audio]
output = auto           ; auto, i2s, pwm or hdmi (HDMI only)
volume = 80

[editor]
tab = 4
tabs = no               ; yes: Tab inserts a tab character
autoindent = yes

[commander]
hidden = no             ; show hidden and dot files

[boot]
welcome = yes           ; the two BIOS screens at power-on
firmware =              ; the UF2 launched last
start = no              ; started at power-on after 4 s (a key there: no)
size = 0                ; the file when it was written (size, FAT date and time)
stamp = 0

[wifi]
ssid =
password =

[time]
zone = +0               ; hours (and minutes) east of UTC: +3, -5, +5:30
ntp = no                ; the clock set from the internet at boot
```

## Stopping a program

Ctrl+C or Ctrl+Break stops any program, even a loop that never calls the
firmware. A program that hangs inside the firmware is caught by the watchdog:
the board restarts into the commander and the console reports where it hung.
