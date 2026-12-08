# PicoMite's loadable programs in frank-dev

Source: Peter Mather's [PicoMite](https://github.com/UKTailwind/PicoMite) V8.00.00RC2, commit
`ce545d2443ae9396f4ad1b27f42e1d4a6916d1ff` (2026-12-07). MIT License (`LICENSE`), as each file says.

Taken as they are:

| PicoMite | here | what |
|---|---|---|
| `loader/pmimg.h` | `loader/pmimg.h` | the `.app` file: its header, the start block, the services table |
| `loader/pmdouble.h` | `loader/pmdouble.h` | the double-precision routines a program takes from the firmware |
| `tools/sdk/` | `tools/sdk/` | building a `.app` on a PC: `build.py`, `mkimage.py`, `app.ld`, `crt0.c`, `syscalls.c`, `fwdouble.S`, examples |

Changed here: `tools/sdk/build.py` keeps three of GCC 14's new errors as warnings
(implicit declarations, incompatible pointers, int conversions), which the PicoMite's GCC 13.3 only warned of
(marked `frank-dev`).

Not taken: the USER modules (`loader/pmuser.h`, `tools/sdk/cmm2user.h`, `userlib.c`, `examples/user/`), which extend
MMBasic, and `examples/flashprobe.c`, which reprograms the flash's timing. The firmware's side of the loader
(`misc/Loader.c`, `misc/LoaderNet.c`) is under MMBasic's licence and is not used: frank-dev's own is `src/app/app.c`,
written from `pmimg.h`.

The apps (`apps/` there: the C64, the ZX Spectrum, CP/M, the NES, the BBC Micro, Doom, zip...) are not copied: each
is a separate program, most under the GPL of what it ports. PicoMite's releases carry them built
(`PicoMite_Programs-<version>.zip`), and they run on frank-dev from the card as they are.
