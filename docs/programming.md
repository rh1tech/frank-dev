# Writing programs

A program is C (or Lua) using the C library and `<fk.h>` ([api.md](api.md)).
Other languages run from the card ([languages.md](languages.md)); their
interpreters are programs like these, built with `tools/fkcc`.
There are three ways to build one, and their programs are interchangeable:

| | Where | Speed of the code | Speed of the build |
|---|---|---|---|
| TinyCC | on the board: `run x.c`, `tcc`, the IDE | unoptimised | a fraction of a second |
| gcc 2.95.3 | on the board: `gcc` | optimised (`-O2`), Thumb-1 | a few seconds a file |
| `tools/fkcc` | on a PC: arm-none-eabi-gcc | today's gcc's `-O2`, Thumb-2 | instant |

A float Mandelbrot runs about three times faster built with gcc than with
TinyCC; DOOM's timedemo runs at 50 frames a second built by `fkcc` and 43 by
gcc 2.95 on the board.

## Hello

```c
#include <stdio.h>
#include <fk.h>

int main(void) {
    fk_text_clear(FK_ATTR(FK_WHITE, FK_BLUE));
    fk_text_puts(2, 1, "hello", FK_ATTR(FK_YELLOW, FK_BLUE));
    fk_key_t k;
    fk_key_wait(&k);
    return 0;
}
```

`run hello.c` (or Enter on it, or Ctrl+F9 in the IDE) compiles it in memory
and runs it. `main(argc, argv)` gets the words after the file name.

## TinyCC on the board

TinyCC 0.9.27 with a Thumb-2 back end, in the firmware.

- `run x.c [args]`: compile in memory and run.
- `tcc -c x.c` an object, `tcc -o x.elf a.c b.c` a program to run later
  (`run x.elf`), `tcc -E x.c` the preprocessed source.
- A project, `x.rsp`: sources and options compiled together
  ([usage.md](usage.md#projects)).

C99 and some of C11; floats use the FPU. The code is unoptimised, so a hot
loop is better built by gcc.

## gcc 2.95.3 on the board

```
gcc [-O0|-O1|-O2|-Os] [-c|-S|-E] [-o OUT] [-Idir] [-Dname[=v]] [-Uname] [-include F] [-w] [-v] FILE... [@RSP]
```

FILE is a `.c` (compiled), a `.s` (assembled), or a `.o` or `.elf` (linked).
Without `-c`, `-S` or `-E` the objects are linked into `a.elf` (or `-o`'s
name), which runs as any program (`run a.elf`). `@RSP` reads more options and
files from a response file, `#` starting a comment:

```
# DOOM: gcc @doom.gcc in examples/doom
-O2 -o doom.elf -Ishim -Idg -Isnd -I. -include shim/doom_libc.h
-DCMAP256 -DFEATURE_SOUND
dg/am_map.c dg/d_event.c ...
```

`-v` shows each step. A file goes through TinyCC's preprocessor (with
`__GCC295__` and `__GNUC__` 2.95 defined), gcc's compiler proper (`cc1`, at
`/frankdev/gcc/cc1.elf`: built by `tools/gcc295/build.sh`, put on the card
by `tools/sdcard.sh`), and fkas, the firmware's Thumb-1 assembler; TinyCC
links. Loading `cc1` takes about a second, compiling a file a few more; DOOM's
89 files build in under ten minutes, Prince of Persia's 24 in about five.

A huge function can be more than the board's 8 MB hold at `-O1` and up: gcc
2.95's global register allocator needs memory by the square of a function's
registers. Then that file is compiled again at `-O0`, the rest at the level
asked: "gcc: Z80.c does not fit in memory at -O2: compiled at -O0" (the ZX
Spectrum's opcode switches; it still runs in real time). cc1 runs on a 1 MB
stack in PSRAM, under the processor's stack limit: deeper is a "Stack
overflow" crash, not a heap written over.

The language is gcc 2.95's C (C89 with GNU extensions), with frank-dev's
additions:

- declarations among statements, and `for (int i = 0; ...)` (C99)
- unnamed struct and union members, and designated initialisers into them (C11)
- `#pragma pack(push, n)` and `#pragma pack(pop)`
- structure layout as the ARM ABI has it (the firmware's, TinyCC's), doubles
  low word first

Not there: `_Bool` (`<stdbool.h>` makes `bool` an `unsigned char`), flexible
array members written `[]` (write `[0]`), `__builtin_bswap*`, variable-length
arrays in the C99 sense (GNU's are), and C11's `_Static_assert`. A double
passed to a variadic function, or a `long long` or double inside a structure,
is aligned to 4 bytes where the ARM ABI aligns to 8: fine within a program,
but it matters for such a value passed to the firmware's `printf` after an odd
number of words. Code is Thumb-1, so floats go through the firmware's
soft-float helpers (not the FPU).

## Programs built on a PC

`tools/fkcc` builds with arm-none-eabi-gcc, optimised, against the same
headers the board compiles with:

```
tools/fkcc -O2 -o game.elf main.c map.c
tools/upload.py game.elf /games/game.elf /dev/cu.usbmodemXXXX   # or copy it to the card
```

On the board: `run game.elf`, or Enter on it. The `.elf` is one relocatable
object (`ld -r`); the board links it when it runs it, binding it to the
firmware by name. `fkcc` checks every function the program calls against the
firmware's export list and refuses the build if one is missing. The ABI is
the firmware's: Cortex-M33, Thumb-2, FPU code with soft-float calls (`softfp`),
`int`-sized enums. Assembly (`.S`) is fine. `examples/doom/build.sh` and
`examples/prince/build.sh` are full ports built this way.

`uf2 game.elf` on the board makes such a program, or any other, a firmware of
its own ([usage.md](usage.md#a-program-as-a-firmware)).

## PicoMite programs

A program built for PicoMite V8's loader (`RUN "name.app"`) runs here too
([usage.md](usage.md#picomite-programs-app)). `third_party/picomite/tools/sdk`
is PicoMite's SDK (MIT): newlib, a `crt0`, the linker script and `mkimage.py`,
which makes the `.app` from an ELF linked at 0x11000000 with its relocations.

```
python3 third_party/picomite/tools/sdk/build.py out/hello.app hello.c
python3 third_party/picomite/tools/sdk/build.py out/game.app main.c gfx.c --stack 65536 --sram gfx.c
```

The program includes `cmm2.h` and calls the firmware through `cmm2->...`
(`loader/pmimg.h` lists the services; `tools/sdk/README.md` and its
`examples/` show each group). Ordinary C works through newlib: `printf` to
the screen, `fopen` on the card, `malloc` from the program's heap (the PSRAM
the loader gives it). Call `cmm2->poll()` often (each frame): it is where the
keys, the network and Ctrl+C are seen. `--sram FILE` puts a file's code in the
SRAM, copied there for the run; frank-dev's SRAM is smaller than a PicoMite's,
so keep that part and the stack modest.

The loader (`src/app/app.c`) is frank-dev's own, written from `pmimg.h`; it
checks the header and the CRC, moves the image by its relocations, copies the
SRAM part, and runs the program in thread mode on the process stack with
PSPLIM set, as the PicoMite does (some programs move the stack themselves).
The services are frank-dev's parts: the files, the graphics modes in the
PicoMite's pixel order, the keys, the mixer, the expansion header, the ESP
module's sockets. A `.app` and a TinyCC program are different worlds: the
first has its own C library and sees only the services; the second is linked
to the firmware by name and sees `<fk.h>`.

## What a program has

- **Memory**: `malloc` from PSRAM, several MB; a 64 KB stack in SRAM (gcc's
  `cc1` gets 256 KB in PSRAM). All of it comes back when the program ends.
- **The screen**: text, or a graphics mode of its choosing; the commander's
  screen comes back afterwards (Ctrl+O shows what a program printed).
- **Files**: on the card, eight open at a time; relative paths from the
  directory it was started in.
- **Time**: `fk_time_us()`, the RTC, `fk_gfx_vsync()` for frames.
- **Stopping**: `return` from `main`, `exit()` or Ctrl+C end it and give
  everything back. A loop that never calls the firmware is still stopped by
  Ctrl+C, but should call `fk_yield()` now and then to keep the board
  serviced. A fault (a bad pointer, say) restarts the board, which reports it
  on the console.

## Debugging

`printf` to the screen is the first tool. For a program that faults or hangs,
the development console's `prog` command ([console.md](console.md)) gives the
address its code was loaded at; with that, an SWD probe and gdb
(`add-symbol-file prog.elf -s .text ADDR`) can set breakpoints and read its
stack. `fkcc`'s `.elf` keeps its symbols.
