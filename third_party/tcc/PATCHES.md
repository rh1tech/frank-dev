# TinyCC in frank-dev

Source: DnCraptor's [pico-mm](https://github.com/DnCraptor/pico-mm) `core/tcc`, commit
`d3297085757324b07fecfb9a621dfb2f2a79d04a` (2026-12-04): TinyCC 0.9.27 with Erlend J.
Sveen's Thumb-2 code generator (`arm-thumb-gen.c`, `arm-thumb-instructions.c`) and
pico-mm's host hooks, each marked `TCC_HOSTED` (pico-mm's macro, renamed here).
Licence: LGPL-2.1-or-later (`COPYING`).

Taken as they are: every `.c`, `.h` and `.def` of `core/tcc` and `COPYING`.

Not taken (pico-mm's own code, under its own licence; frank-dev has its own):

| pico-mm | frank-dev |
|---|---|
| `tcc_picomite.h`, `tcc_picomite.c` (the host) | `src/cc/tcc_host.h`, `src/cc/tcc_frank.c` |
| `tcc_time.h`, `tcc_time.c` | `src/cc/tcc_time.h`, in `src/cc/tcc_frank.c` |
| `mos_trace.h` | `src/cc/mos_trace.h` |
| `config.h` | `config.h` here, rewritten |
| `include/` (the C headers of programs) | `src/cc/include/` |
| `cmake/tcc_rom_headers.cmake` | `tools/mkrom.py` |

Changed here:

- `tcc.h`: `#include "tcc_picomite.h"` is `#include "tcc_host.h"`.
- `config.h`: frank-dev's (the same settings: Thumb-2, EABI, VFP code, soft-float calls,
  static, headers at `rom:/include`; version `0.9.27-frankdev`).
- `libtcc.c`, `args_parser_make_argv`: in a response file (`@file`, frank-dev's `.rsp`
  projects) a `#` where a word would start makes the rest of the line a comment
  (marked `TCC_FRANK`).
- `arm-thumb-instructions.c`, `th_offset_to_reg`: a local more than 255 bytes below the
  frame pointer is addressed through r12 = -offset, made with `rsbs`, which set the flags.
  Between the halves of a 64-bit subtract (`subs`, load the high word, `sbcs`) that lost
  the carry: `t = fk_time_us() - t0` came out 2^32 low in a function with a big frame.
  Now `rsb`, which leaves the flags alone (marked `TCC_FRANK`).
- `arm-thumb-instructions.c`, `gen_opi_regular` and `gen_opi_regular_reg`: the low half
  of a 64-bit add or subtract (opcodes 9, 5 and the reversed 7) must set the carry for the
  `adc`/`sbc` that follows. `rsb`'s one encoding never did (`800000ull - x` came out 2^32
  low), nor did the 32-bit `add`/`sub` forms (high registers, constants over 255). Now
  `adds.w`/`subs.w`/`rsbs.w`, and only the 16-bit immediate forms, which set it (marked
  `TCC_FRANK`).
- `tccrun.c`, `tcc_run`: once the sections are copied into the run's memory and the
  constructors have run, the sections' own buffers are freed before `main` (the symbol
  table, its strings and hash stay for the destructors' lookup). A program loaded from a
  big object no longer sits in memory twice: gcc 2.95's `cc1` (1.4 MB) left `Z80.c` too
  little to compile in (marked `TCC_FRANK`).
- `tcc.c`: `pico_tcc_csub` only with `TCC_IS_NATIVE`: the desktop build (`host/`) compiles
  TinyCC as a cross compiler, without `tccrun.c`.

The host keeps pico-mm's hook names (`tcc_pm_*`), so the sources stay as they are. pico-mm's
C CSUB code (`tcc_pm_relocate_csub`, `pico_tcc_csub`) is compiled in and not used.
