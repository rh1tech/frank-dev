/*
 * frank-dev — the C compiler on the board: TinyCC (third_party/tcc), hosted
 * by tcc_frank.c.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>

/* Compile a C file in memory and run its main() with argv (argv[0] is the
 * file). cwd: the directory relative names are taken from (UTF-8, "/x").
 * Returns main()'s result, or -1 if it did not compile or was stopped. */
int cc_run(const char *cwd, int argc, char **argv);
/* cc_run on a stack of stack_bytes in PSRAM instead of the 64 KB in SRAM (gcc
 * 2.95's cc1 goes deeper than that on a big function) */
int cc_run_stack(const char *cwd, int argc, char **argv, unsigned stack_bytes);
/* A project: a response file (.rsp) with the sources and options, as many
 * lines as wanted ("-DX=1 -I inc main.c util.c"), compiled and run with
 * args (argv[0] of the program is "@"). The same return as cc_run. */
int cc_run_project(const char *cwd, const char *rsp, int argc, char **args);
/* firmware code that runs as a program (Lua's interpreter): main_fn inside a
 * run (its heap, files, the screen put back), on the compiler's stack */
int cc_run_native(const char *cwd, int (*main_fn)(int, char **), int argc, char **argv);
/* the project linked into one object (.elf) the board can run */
int cc_make_project(const char *cwd, const char *rsp, const char *out);
/* The tcc command line ("-c x.c", "-o x.elf a.c b.c", "-run x.c", "-v"...);
 * argv[0] is "tcc". Returns 0 on success. */
int cc_tcc(const char *cwd, int argc, char **argv);
/* A file TinyCC reads from memory: `name` opened (read-only) is data[size]
 * (the player's program, an object in the flash: "app:/tetris.elf") */
void cc_set_memfile(const char *name, const void *data, unsigned size);
/* bytes the last compile-and-run took at most (the arena and the program) */
unsigned cc_last_peak(void);

/* The compiler's messages into buf (up to cap bytes, NUL-terminated) instead
 * of onto the screen, until cc_capture_end(), which returns their length. The
 * program's own output is not captured. */
void cc_capture_begin(char *buf, int cap);
int cc_capture_end(void);
/* the last cc_run got as far as main() (it compiled and linked) */
bool cc_program_started(void);
/* a callback when the program is about to start (the IDE shows the user screen) */
void cc_on_start(void (*fn)(void));
