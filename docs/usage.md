# Using frank-dev

## The commander

The board starts into two panels in the manner of Volkov Commander, on the
microSD card, with a command line under them.

| Key | |
|---|---|
| Tab | the other panel |
| Enter | open a directory; run a `.c`, `.rsp`, `.lua` or `.elf` |
| Ins, keypad + - * | select; select or unselect by a mask; invert |
| F1 | help |
| F3 | view a file (text or hex) |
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

The current keyboard layout (EN or RU) shows at the end of the command line;
Alt+Shift switches it (Ctrl+Shift or Alt+Space in the settings).

## The shell

The command line takes these, as do scripts of the console:

| Command | |
|---|---|
| `cd [dir]`, `cd..` | the directory |
| `dir [path]` (`ls`) | list files |
| `type file` (`cat`) | show a text file |
| `view file` | the viewer |
| `copy src dst` (`cp`) | copy files and directories |
| `move src dst` (`mv`, `ren`) | move or rename |
| `del path...` (`rm`) | delete, directories with everything in them |
| `md dir`, `rd dir` | make, remove a directory |
| `edit [file]` | the IDE |
| `run file [args]` | run a C source (compiled in memory by TinyCC), a project (`.rsp`), a Lua script or an object (`.elf`, `.o`) |
| `tcc ...` | TinyCC's own command line (`tcc -c x.c`, `tcc -o x.elf a.c b.c`) |
| `gcc ...` | gcc 2.95.3 ([programming.md](programming.md)) |
| `lua [file]` | Lua: a script, or a prompt (`=expr` prints, Ctrl+Z leaves) |
| `net [scan \| join SSID PASSWORD \| off \| dns HOST \| get URL [FILE]]` | the network |
| `font [vga \| terminus]` | the screen's font |
| `mode 640 \| 800` | the resolution |
| `mem`, `ver`, `date [Y-M-D]`, `time [h:m:s]`, `cls`, `echo` | |
| `restart`, `bootsel` | restart the board, or into its USB bootloader |

`HELP` lists them on the board.

## The IDE

F4 in the commander, or `edit file.c`, opens the IDE in the manner of Turbo
Pascal: a menu bar (F10 or Alt+letter) and up to nine files in overlapping
windows, with C and Lua highlighting.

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

## The network

The ESP-01 runs frank-netcard. F9, Network scans and joins; the network is
kept in the settings and joined at every boot. On the command line: `net`
(the status), `net scan`, `net join SSID PASSWORD`, `net off`, `net dns HOST`,
`net get URL [FILE]`. Programs get Wi-Fi, DNS, four sockets (TCP, TLS, UDP)
and an HTTP GET ([api.md](api.md)).

## The settings

`/.config/frankdev/settings.ini`, written by the menus and fine to edit by
hand (`;` starts a comment, unknown keys are ignored):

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

[wifi]
ssid =
password =
```

## Stopping a program

Ctrl+C or Ctrl+Break stops any program, even a loop that never calls the
firmware. A program that hangs inside the firmware is caught by the watchdog:
the board restarts into the commander and the console reports where it hung.
