/*
 * frank-dev — what TinyCC needs from the firmware (implemented in tcc_frank.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The TinyCC sources (third_party/tcc) call these by the names pico-mm gave
 * its hooks (tcc_pm_*), so they are kept. TinyCC includes this file from
 * tcc.h with TCC_PM_REDIRECT_LIBC defined: its libc calls then go here, by
 * function-like macros, so a struct member of the same name is left alone.
 *
 * Paths are frank-dev's: "/dir/file.c", "C:\dir\file.c", relative to the
 * current directory. The C headers of compiled programs are built into the
 * firmware and found under "rom:/include".
 */
#ifndef FRANKDEV_TCC_HOST_H
#define FRANKDEV_TCC_HOST_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TCC_PM_ROM_INCLUDE "rom:/include"

typedef struct {
    const char *name;            /* the path under rom:/include */
    const unsigned char *data;
    unsigned int size;
} tcc_rom_file_t;
extern const tcc_rom_file_t tcc_rom_files[];   /* generated: tools/mkrom.py */
extern const unsigned int tcc_rom_count;

/* macros defined for every compile, NULL-terminated ("__FRANKDEV__", ...) */
extern const char *const tcc_pm_predefined[];

/* memory: an arena of the compile-and-run, released whole when it ends */
void *tcc_pm_malloc(size_t size);
void *tcc_pm_realloc(void *ptr, size_t size);
void tcc_pm_free(void *ptr);

/* files */
int tcc_pm_open(const char *path, int flags, ...);
int tcc_pm_read(int fd, void *buf, unsigned int count);
long tcc_pm_lseek(int fd, long offset, int whence);
int tcc_pm_close(int fd);
int tcc_pm_unlink(const char *path);
FILE *tcc_pm_fopen(const char *path, const char *mode);
int tcc_pm_fclose(FILE *f);
size_t tcc_pm_fwrite(const void *ptr, size_t size, size_t nmemb, FILE *f);
size_t tcc_pm_fread(void *ptr, size_t size, size_t nmemb, FILE *f);
int tcc_pm_fseek(FILE *f, long offset, int whence);
long tcc_pm_ftell(FILE *f);
int tcc_pm_fputc(int c, FILE *f);
int tcc_pm_fputs(const char *s, FILE *f);
int tcc_pm_fflush(FILE *f);

/* the console: stdout and stderr are the screen (the terminal) */
int tcc_pm_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int tcc_pm_fprintf(FILE *f, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
int tcc_pm_vfprintf(FILE *f, const char *fmt, va_list ap);
int tcc_pm_puts(const char *s);
int tcc_pm_putchar(int c);
char *tcc_pm_getenv(const char *name);
void tcc_pm_exit(int code) __attribute__((noreturn));

/* time */
unsigned int tcc_pm_clock_ms(void);
time_t tcc_pm_time(void);        /* (time_t)-1: no clock */

/* -run: the program's library is the firmware */
void *tcc_pm_resolve_symbol(const char *name);
int tcc_pm_call_main(int (*prog_main)(int, char **), int argc, char **argv);
void tcc_pm_code_ready(void *ptr, unsigned long length);

/* the command line (third_party/tcc/tcc.c) */
int pico_tcc_main(int argc, char **argv);
/* TinyCC's globals pointing into an abandoned arena (libtcc.c) */
void tcc_pm_forget_globals(void);

/* pico-mm's C CSUBs: compiled in, not used by frank-dev */
#define TCC_PM_CSUB_MAGIC 0x42555343u
uint32_t tcc_pm_firmware_id(void);

#ifdef TCC_PM_REDIRECT_LIBC
#undef open
#undef read
#undef lseek
#undef close
#undef unlink
#undef remove
#undef fopen
#undef fclose
#undef fwrite
#undef fread
#undef fseek
#undef ftell
#undef fputc
#undef fputs
#undef fflush
#undef printf
#undef fprintf
#undef vfprintf
#undef puts
#undef putchar
#undef getenv
#undef exit
#define open(...) tcc_pm_open(__VA_ARGS__)
#define read(fd, buf, n) tcc_pm_read(fd, buf, n)
#define lseek(fd, off, wh) tcc_pm_lseek(fd, off, wh)
#define close(fd) tcc_pm_close(fd)
#define unlink(p) tcc_pm_unlink(p)
#define remove(p) tcc_pm_unlink(p)
#define fopen(p, m) tcc_pm_fopen(p, m)
#define fclose(f) tcc_pm_fclose(f)
#define fwrite(p, s, n, f) tcc_pm_fwrite(p, s, n, f)
#define fread(p, s, n, f) tcc_pm_fread(p, s, n, f)
#define fseek(f, o, w) tcc_pm_fseek(f, o, w)
#define ftell(f) tcc_pm_ftell(f)
#define fputc(c, f) tcc_pm_fputc(c, f)
#define fputs(s, f) tcc_pm_fputs(s, f)
#define fflush(f) tcc_pm_fflush(f)
#define printf(...) tcc_pm_printf(__VA_ARGS__)
#define fprintf(...) tcc_pm_fprintf(__VA_ARGS__)
#define vfprintf(f, fmt, ap) tcc_pm_vfprintf(f, fmt, ap)
#define puts(s) tcc_pm_puts(s)
#define putchar(c) tcc_pm_putchar(c)
#define getenv(n) tcc_pm_getenv(n)
#define exit(c) tcc_pm_exit(c)
#endif

#ifdef __cplusplus
}
#endif

#endif
