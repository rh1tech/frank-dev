/*
 * frank-dev — the run of a compiled program: its memory, files and console,
 * and the end of it (return from main, exit(), Ctrl+Break), after which
 * everything it took is given back.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Programs call the firmware by name (exports.c): the C library they see is
 * this file's (printf to the screen, files on the card, malloc on a heap that
 * is emptied when they end) and the rest of the firmware's (string, math).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---- tracked heaps: everything is freed at once by heap_release ---- */
typedef struct heap_blk heap_blk_t;
typedef struct {
    heap_blk_t *head;
    size_t bytes, peak;
    unsigned blocks;
} heap_t;
void *heap_alloc(heap_t *h, size_t n);
void *heap_calloc(heap_t *h, size_t n, size_t m);
void *heap_realloc(heap_t *h, void *p, size_t n);
void heap_free(heap_t *h, void *p);
void heap_release(heap_t *h);

/* the compiler's arena (tcc_frank.c) and the program's heap */
extern heap_t cc_heap, prog_heap;
/* set when an allocation of either failed (the caller clears it): a program
 * that stopped for want of memory, told from one that stopped on an error */
extern bool heap_failed;

/* ---- the run ---- */
/* main() on the calling stack; returns its result, exit()'s code, or -1 for
 * Ctrl+Break. Files are closed, memory freed, the console put back after. */
int prog_call_main(int (*prog_main)(int, char **), int argc, char **argv);
bool prog_running(void);
/* the running program's file (argv[0]), or NULL: for the crash screen */
const char *prog_current(void);
void prog_exit(int code) __attribute__((noreturn));
/* from every library call: the system kept alive (watchdog, keys, console),
 * and the program stopped on Ctrl+Break */
void prog_service(void);

/* the console's output, UTF-8 bytes (shared with the compiler's messages) */
void con_write(const char *s, size_t n);

/* ---- the run's C library for firmware code that runs as a program (Lua):
 * files on the card relative to the run's directory, the console, closed at
 * the end of the run ---- */
#include <stdarg.h>
typedef struct __fk_file PFILE;
PFILE *pf_stdin(void);
PFILE *pf_stdout(void);
PFILE *pf_stderr(void);
PFILE *pf_open(const char *path, const char *mode);
PFILE *pf_reopen(const char *path, const char *mode, PFILE *f);
int pf_close(PFILE *f);
size_t pf_read(void *p, size_t size, size_t n, PFILE *f);
size_t pf_write(const void *p, size_t size, size_t n, PFILE *f);
int pf_getc(PFILE *f);
int pf_ungetc(int c, PFILE *f);
char *pf_gets(char *s, int n, PFILE *f);
int pf_putc(int c, PFILE *f);
int pf_puts(const char *s, PFILE *f);
int pf_seek(PFILE *f, long off, int whence);
long pf_tell(PFILE *f);
int pf_flush(PFILE *f);
int pf_eof(PFILE *f);
int pf_error(PFILE *f);
void pf_clearerr(PFILE *f);
int pf_vprintf(PFILE *f, const char *fmt, va_list ap);
int pf_printf(PFILE *f, const char *fmt, ...);
int pf_remove(const char *path);
int pf_rename(const char *a, const char *b);
long long pf_time(long long *t);
unsigned long pf_clock(void);

/* ---- the firmware's symbols for programs (exports.c) ---- */
void *exports_lookup(const char *name);
unsigned exports_count(void);
