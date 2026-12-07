/*
 * frank-dev — TinyCC's host (tcc_host.h) and the compiler's entry points (cc.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Written for frank-dev after the design of the host in DnCraptor's pico-mm,
 * where this TinyCC comes from: TinyCC's memory is an arena released whole at
 * the end, its files are the card's (FatFs) and the built-in headers
 * ("rom:/include"), its messages go to the screen, and the compiler and the
 * program it runs share a private stack in SRAM, entered and left by one
 * function so that exit(), Ctrl+Break and TinyCC's fatal errors all come back
 * to the same place.
 */
#include "cc.h"

#include <fcntl.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "api/guard.h"
#include "api/prog.h"
#include "ff.h"
#include "frank/platform.h"
#include "fs/fsx.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "sys/clock.h"
#include "sys/sys.h"
#include "tcc_host.h"
#include "tcc_time.h"
#include "term/term.h"

extern char prog_cwd[FSX_PATH];   /* prog.c: relative names of files */

/* ---- memory ---- */

void *tcc_pm_malloc(size_t size) { return heap_alloc(&cc_heap, size); }
/* the watchdog is fed here too: loading a big program (cc1.elf, 1.4 MB) grows
 * its sections for longer than the watchdog waits */
/* the stack the last run and the deepest run took (the console's "prog") */
unsigned cc_stack_used, cc_stack_peak;

/* where loading a program's time goes (the console's "prog") */
uint32_t cc_stat_read_us, cc_stat_read_n, cc_stat_read_bytes, cc_stat_realloc_us, cc_stat_realloc_n,
    cc_stat_realloc_bytes;

void *tcc_pm_realloc(void *ptr, size_t size) {
    frank_watchdog_feed();
    const uint32_t t = time_us_32();
    void *r = heap_realloc(&cc_heap, ptr, size);
    cc_stat_realloc_us += time_us_32() - t, cc_stat_realloc_n++, cc_stat_realloc_bytes += size;
    return r;
}
void tcc_pm_free(void *ptr) { heap_free(&cc_heap, ptr); }

const char *const tcc_pm_predefined[] = {"__FRANKDEV__", "__RP2350__", NULL};

/* ---- files: descriptors ---- */

#define MAX_FD 8
#define FD_BASE 3
typedef struct {
    uint8_t used, rom;
    const tcc_rom_file_t *rf;
    uint32_t pos;
    FIL f;
} hfd_t;
static hfd_t fds[MAX_FD];

/* one file in memory (the player's program, in the flash): cc_set_memfile */
static tcc_rom_file_t memfile;

void cc_set_memfile(const char *name, const void *data, unsigned size) {
    memfile.name = name, memfile.data = data, memfile.size = size;
}

static const tcc_rom_file_t *rom_find(const char *path) {
    if (memfile.name && !strcmp(path, memfile.name)) return &memfile;
    const size_t n = strlen(TCC_PM_ROM_INCLUDE);
    if (strncmp(path, TCC_PM_ROM_INCLUDE, n) || path[n] != '/') return NULL;
    for (unsigned i = 0; i < tcc_rom_count; i++)
        if (!strcmp(tcc_rom_files[i].name, path + n + 1)) return &tcc_rom_files[i];
    return NULL;
}

int tcc_pm_open(const char *path, int flags, ...) {
    sys_poll();
    int i = 0;
    while (i < MAX_FD && fds[i].used) i++;
    if (i == MAX_FD) return -1;
    hfd_t *h = &fds[i];
    if (!strncmp(path, "rom:", 4) || (memfile.name && !strcmp(path, memfile.name))) {
        if ((flags & O_ACCMODE) != O_RDONLY || !(h->rf = rom_find(path))) return -1;
        h->rom = 1, h->pos = 0;
    } else {
        char full[FSX_PATH];
        fsx_join(prog_cwd, path, full);
        BYTE m = FA_READ;
        if ((flags & O_ACCMODE) != O_RDONLY) m = FA_WRITE | ((flags & O_TRUNC) ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS);
        if (f_open(&h->f, full, m) != FR_OK) return -1;
        h->rom = 0;
    }
    h->used = 1;
    return FD_BASE + i;
}

static hfd_t *fd_get(int fd) {
    fd -= FD_BASE;
    return fd >= 0 && fd < MAX_FD && fds[fd].used ? &fds[fd] : NULL;
}

int tcc_pm_read(int fd, void *buf, unsigned int count) {
    hfd_t *h = fd_get(fd);
    if (!h) return -1;
    sys_poll();
    if (h->rom) {
        const uint32_t left = h->rf->size - h->pos;
        if (count > left) count = left;
        memcpy(buf, h->rf->data + h->pos, count);
        h->pos += count;
        return (int)count;
    }
    UINT r = 0;
    frank_watchdog_feed();
    const uint32_t t = time_us_32();
    const int res = f_read(&h->f, buf, count, &r) == FR_OK ? (int)r : -1;
    cc_stat_read_us += time_us_32() - t, cc_stat_read_n++, cc_stat_read_bytes += r;
    return res;
}

long tcc_pm_lseek(int fd, long offset, int whence) {
    hfd_t *h = fd_get(fd);
    if (!h) return -1;
    if (h->rom) {
        long p = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (long)h->pos : (long)h->rf->size;
        p += offset;
        if (p < 0 || p > (long)h->rf->size) return -1;
        h->pos = (uint32_t)p;
        return p;
    }
    FSIZE_t base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? f_tell(&h->f) : f_size(&h->f);
    if (f_lseek(&h->f, base + (FSIZE_t)offset) != FR_OK) return -1;
    return (long)f_tell(&h->f);
}

int tcc_pm_close(int fd) {
    hfd_t *h = fd_get(fd);
    if (!h) return -1;
    if (!h->rom) f_close(&h->f);
    h->used = 0;
    return 0;
}

int tcc_pm_unlink(const char *path) {
    char full[FSX_PATH];
    fsx_join(prog_cwd, path, full);
    return f_unlink(full) == FR_OK ? 0 : -1;
}

/* ---- files: streams (output objects, response files) ---- */

#define HF_MAGIC 0x46484654u
typedef struct {
    uint32_t magic;
    FIL f;
} hfile_t;
static hfile_t hfiles[4];

static bool is_console(FILE *f) { return f == stdout || f == stderr; }

FILE *tcc_pm_fopen(const char *path, const char *mode) {
    hfile_t *h = NULL;
    for (int i = 0; i < 4; i++)
        if (hfiles[i].magic != HF_MAGIC) { h = &hfiles[i]; break; }
    if (!h) return NULL;
    char full[FSX_PATH];
    fsx_join(prog_cwd, path, full);
    const BYTE m = mode[0] == 'r' ? FA_READ : mode[0] == 'a' ? (FA_WRITE | FA_OPEN_APPEND) : (FA_WRITE | FA_CREATE_ALWAYS);
    if (f_open(&h->f, full, m) != FR_OK) return NULL;
    h->magic = HF_MAGIC;
    return (FILE *)h;
}

static hfile_t *hf(FILE *f) {
    hfile_t *h = (hfile_t *)f;
    return h && !is_console(f) && h->magic == HF_MAGIC ? h : NULL;
}

int tcc_pm_fclose(FILE *f) {
    hfile_t *h = hf(f);
    if (!h) return 0;
    f_close(&h->f);
    h->magic = 0;
    return 0;
}

static char *cap_buf;
static int cap_len, cap_size;

size_t tcc_pm_fwrite(const void *p, size_t size, size_t n, FILE *f) {
    if (is_console(f)) {
        if (cap_buf && !prog_running()) {        /* the IDE takes the compiler's messages */
            const int k = (int)(size * n), room = cap_size - 1 - cap_len, c = k < room ? k : room;
            if (c > 0) memcpy(cap_buf + cap_len, p, (size_t)c), cap_len += c, cap_buf[cap_len] = 0;
            return n;
        }
        con_write(p, size * n);
        return n;
    }
    hfile_t *h = hf(f);
    if (!h || !size) return 0;
    UINT w = 0;
    sys_poll();
    f_write(&h->f, p, (UINT)(size * n), &w);
    return w / size;
}

size_t tcc_pm_fread(void *p, size_t size, size_t n, FILE *f) {
    hfile_t *h = hf(f);
    if (!h || !size) return 0;
    UINT r = 0;
    f_read(&h->f, p, (UINT)(size * n), &r);
    return r / size;
}

int tcc_pm_fseek(FILE *f, long off, int whence) {
    hfile_t *h = hf(f);
    if (!h) return -1;
    FSIZE_t base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? f_tell(&h->f) : f_size(&h->f);
    return f_lseek(&h->f, base + (FSIZE_t)off) == FR_OK ? 0 : -1;
}

long tcc_pm_ftell(FILE *f) {
    hfile_t *h = hf(f);
    return h ? (long)f_tell(&h->f) : -1;
}

int tcc_pm_fputc(int c, FILE *f) {
    const char ch = (char)c;
    return tcc_pm_fwrite(&ch, 1, 1, f) == 1 ? c : EOF;
}
int tcc_pm_fputs(const char *s, FILE *f) { return tcc_pm_fwrite(s, 1, strlen(s), f) ? 0 : EOF; }
int tcc_pm_fflush(FILE *f) {
    hfile_t *h = hf(f);
    if (h) f_sync(&h->f);
    return 0;
}

/* ---- console ---- */

static bool started;
static void (*start_fn)(void);

void cc_capture_begin(char *buf, int cap) {
    cap_buf = buf, cap_size = cap, cap_len = 0;
    if (buf && cap) buf[0] = 0;
}
int cc_capture_end(void) {
    cap_buf = NULL;
    return cap_len;
}
bool cc_program_started(void) { return started; }
void cc_on_start(void (*fn)(void)) { start_fn = fn; }

int tcc_pm_vfprintf(FILE *f, const char *fmt, va_list ap) {
    char buf[512];
    const int n = vsnprintf(buf, sizeof buf, fmt, ap);
    if (n > 0) tcc_pm_fwrite(buf, 1, (size_t)(n < (int)sizeof buf ? n : (int)sizeof buf - 1), f);
    if (n > 0 && is_console(f)) printf("%s", buf);       /* and on the USB console, for the bench */
    return n;
}
int tcc_pm_fprintf(FILE *f, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = tcc_pm_vfprintf(f, fmt, ap);
    va_end(ap);
    return n;
}
int tcc_pm_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = tcc_pm_vfprintf(stdout, fmt, ap);
    va_end(ap);
    return n;
}
int tcc_pm_puts(const char *s) {
    tcc_pm_fputs(s, stdout);
    return tcc_pm_fputc('\n', stdout);
}
int tcc_pm_putchar(int c) { return tcc_pm_fputc(c, stdout); }
char *tcc_pm_getenv(const char *name) {
    (void)name;
    return NULL;
}

/* ---- time ---- */

unsigned int tcc_pm_clock_ms(void) { return to_ms_since_boot(get_absolute_time()); }
time_t tcc_pm_time(void) {
    frank_rtc_time_t c;
    if (!clock_now(&c)) return (time_t)-1;
    struct tm tm = {.tm_year = c.year - 1900, .tm_mon = c.mon - 1, .tm_mday = c.day,
                    .tm_hour = c.hour, .tm_min = c.min, .tm_sec = c.sec};
    return mktime(&tm);
}
unsigned tcc_clock_ms(void) { return tcc_pm_clock_ms(); }
int tcc_timestamp(time_t *value) {
    const time_t t = tcc_pm_time();
    if (t == (time_t)-1) return -1;
    *value = t;
    return 0;
}

/* ---- running ---- */

void *tcc_pm_resolve_symbol(const char *name) { return exports_lookup(name); }

int tcc_pm_call_main(int (*prog_main)(int, char **), int argc, char **argv) {
    started = true;
    if (start_fn) start_fn();
    return prog_call_main(prog_main, argc, argv);
}

void tcc_pm_code_ready(void *ptr, unsigned long length) {
    guard_add_code(ptr, length);     /* where a running program's own code is */
#ifndef FRANK_HOST
    __dsb();
    __isb();
#endif
}

uint32_t tcc_pm_firmware_id(void) { return 0x46444556u; }   /* "FDEV" */

/* ---- the private stack, and the way out ---- */

#define CC_STACK (64 * 1024)
static uint64_t cc_stack[CC_STACK / 8];         /* SRAM: the compiler and the program run on it */
static uint64_t *run_stack = cc_stack;           /* or a bigger one for a run (cc_run_stack) */
static unsigned run_stack_size = CC_STACK;
static jmp_buf cc_jmp;
static int cc_exit_code;
static unsigned peak;

void tcc_pm_exit(int code) {
    if (prog_running()) prog_exit(code);
    cc_exit_code = code;
    longjmp(cc_jmp, 1);
}

#ifdef FRANK_HOST
/* the desktop build: the compiler runs on the thread's own stack */
static int on_stack(int (*fn)(void *), void *arg, void *top, void *limit) {
    (void)top, (void)limit;
    return fn(arg);
}
static void stack_limit_off(void) {}
#else
/* fn(arg) on the stack whose top is `top`; back on the caller's stack after.
 * MSPLIM is `limit` meanwhile: a run that goes deeper (cc1 on a big function)
 * takes a "Stack overflow" fault, the blue screen, instead of writing over
 * the heap below its stack, which dlmalloc then found broken and abort()ed.
 * CCR.STKOFHFNMIGN lets the fault handler itself run under the limit (the
 * room left for it between the limit and the bottom). */
static int __attribute__((naked, noinline)) on_stack(int (*fn)(void *), void *arg, void *top, void *limit) {
    __asm volatile(
        "push {r4, r5, r6, lr}\n"
        "mov r4, sp\n"
        "mrs r5, msplim\n"
        "mov sp, r2\n"
        "msr msplim, r3\n"
        "mov r2, r0\n"
        "mov r0, r1\n"
        "blx r2\n"
        "msr msplim, r5\n"
        "mov sp, r4\n"
        "pop {r4, r5, r6, pc}\n");
}
/* after a longjmp out of a run (exit(), Ctrl+Break): the limit is still the run's */
static void stack_limit_off(void) { __asm volatile("msr msplim, %0" ::"r"(0)); }
static void stack_limit_init(void) {
    static bool done;
    if (done) return;
    done = true;
    *(volatile uint32_t *)0xE000ED14 |= 1u << 10;   /* CCR.STKOFHFNMIGN */
}
#endif
/* the room under the limit, for the fault handler and the blue screen */
#define STACK_GUARD 2048

typedef struct {
    int argc;
    char **argv;
} cc_args_t;

static int tcc_entry(void *p) {
    cc_args_t *a = p;
    return pico_tcc_main(a->argc, a->argv);
}

static int run_tcc(const char *cwd, int argc, char **argv) {
    strncpy(prog_cwd, cwd, FSX_PATH - 1);
    cc_heap.peak = prog_heap.peak = 0;
    started = false;
    cc_args_t a = {argc, argv};
    int r;
    frank_crumb(STAGE_SHELL, 1);
    /* a pattern on the stack: how deep the run went (the console's "prog") */
    for (unsigned i = 0; i < run_stack_size / 8; i++) run_stack[i] = 0xA5A5A5A5A5A5A5A5ull;
#ifndef FRANK_HOST
    stack_limit_init();
#endif
    if (!setjmp(cc_jmp)) {
        r = on_stack(tcc_entry, &a, (uint8_t *)run_stack + run_stack_size, (uint8_t *)run_stack + STACK_GUARD);
    } else {
        stack_limit_off();
        r = cc_exit_code ? cc_exit_code : 1;   /* TinyCC called exit(): its globals point into the arena */
        tcc_pm_forget_globals();
    }
    guard_clear_code();
    {
        unsigned i = 0;
        while (i < run_stack_size / 8 && run_stack[i] == 0xA5A5A5A5A5A5A5A5ull) i++;
        cc_stack_used = run_stack_size - i * 8;
        if (cc_stack_used > cc_stack_peak) cc_stack_peak = cc_stack_used;
    }
    peak = (unsigned)(cc_heap.peak + prog_heap.peak);
    heap_release(&cc_heap);
    heap_release(&prog_heap);
    for (int i = 0; i < MAX_FD; i++)
        if (fds[i].used) tcc_pm_close(FD_BASE + i);
    for (int i = 0; i < 4; i++)
        if (hfiles[i].magic == HF_MAGIC) tcc_pm_fclose((FILE *)&hfiles[i]);
    return r;
}

/* firmware code run as a program (Lua): main on the private stack, inside a run */
typedef struct {
    int (*main)(int, char **);
    int argc;
    char **argv;
} native_t;

static int native_entry(void *p) {
    native_t *n = p;
    started = true;
    if (start_fn) start_fn();
    return prog_call_main(n->main, n->argc, n->argv);
}

int cc_run_native(const char *cwd, int (*main_fn)(int, char **), int argc, char **argv) {
    strncpy(prog_cwd, cwd, FSX_PATH - 1);
    prog_heap.peak = 0;
    started = false;
    native_t n = {main_fn, argc, argv};
    frank_crumb(STAGE_SHELL, 2);
#ifndef FRANK_HOST
    stack_limit_init();
#endif
    const int r = on_stack(native_entry, &n, (uint8_t *)cc_stack + CC_STACK, (uint8_t *)cc_stack + STACK_GUARD);
    stack_limit_off();
    peak = (unsigned)prog_heap.peak;
    heap_release(&prog_heap);
    return r;
}

#ifdef FRANK_HOST
/* the desktop build: TinyCC's code is Thumb-2, so a run is a compile and a word */
static int host_no_run(int r) {
    tcc_pm_unlink("/.frankdev-host.o");
    if (!r) tcc_pm_fprintf(stderr, "tcc: it compiles; programs run on the board, not in the desktop build\n");
    return -1;
}
#endif

int cc_run(const char *cwd, int argc, char **argv) {
#ifdef FRANK_HOST
    if (argc < 1) return -1;
    char *h[] = {"tcc", "-c", argv[0], "-o", "/.frankdev-host.o", NULL};
    return host_no_run(run_tcc(cwd, 5, h));
#endif
    char *v[24];
    int n = 0;
    v[n++] = "tcc";
    v[n++] = "-run";
    for (int i = 0; i < argc && n < 23; i++) v[n++] = argv[i];
    v[n] = NULL;
    return run_tcc(cwd, n, v);
}

int cc_run_stack(const char *cwd, int argc, char **argv, unsigned stack_bytes) {
#ifdef FRANK_HOST
    (void)stack_bytes;
    return cc_run(cwd, argc, argv);
#else
    uint64_t *st = NULL;
    while (!st && stack_bytes >= 128 * 1024) {      /* as big as asked, else halves */
        st = frank_psram_malloc(stack_bytes);
        if (!st) stack_bytes /= 2;
    }
    if (!st) return cc_run(cwd, argc, argv);
    run_stack = st, run_stack_size = stack_bytes & ~7u;
    const int r = cc_run(cwd, argc, argv);
    run_stack = cc_stack, run_stack_size = CC_STACK;
    free(st);
    return r;
#endif
}

int cc_run_project(const char *cwd, const char *rsp, int argc, char **args) {
    static char at[200];
    snprintf(at, sizeof at, "@%s", rsp);
#ifdef FRANK_HOST
    char *h[] = {"tcc", at, "-o", "/.frankdev-host.o", NULL};
    (void)argc, (void)args;
    return host_no_run(run_tcc(cwd, 4, h));
#endif
    char *v[24];
    int n = 0;
    v[n++] = "tcc";
    v[n++] = at;
    v[n++] = "-run";
    v[n++] = "@";                  /* "tcc files -run @ args": the files are the program */
    for (int i = 0; i < argc && n < 23; i++) v[n++] = args[i];
    v[n] = NULL;
    return run_tcc(cwd, n, v);
}

int cc_make_project(const char *cwd, const char *rsp, const char *out) {
    static char at[200];
    snprintf(at, sizeof at, "@%s", rsp);
    char *v[] = {"tcc", at, "-o", (char *)out, NULL};
    return run_tcc(cwd, 4, v);
}

int cc_tcc(const char *cwd, int argc, char **argv) { return run_tcc(cwd, argc, argv); }

unsigned cc_last_peak(void) { return peak; }
