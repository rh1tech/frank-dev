/*
 * frank-dev — the run of a compiled program and its C library (see prog.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The functions named p_* here are what programs know as printf, fopen,
 * malloc... (exports.c maps the names). Their FILE is this file's, not
 * newlib's: the headers programs compile with (src/cc/include) declare it so.
 */
#include "prog.h"

#include "audio.h"
#include "dev.h"
#include "net/net.h"
#include "guard.h"
#include "thread.h"
#include <ctype.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ff.h"
#include "frank/platform.h"
#include "fs/fsx.h"
#include "kbd/kbd.h"
#include "pico/stdlib.h"
#include "sys/clock.h"
#include "sys/sys.h"
#include "term/term.h"
#include "util/text.h"
#include "video/vid.h"

/* ---- tracked heaps ---- */

struct heap_blk {
    heap_blk_t *next, *prev;
    size_t size;
    size_t cap;         /* what the block holds: realloc grows in place up to it */
    uint32_t magic;
    uint32_t pad;       /* 24 bytes: the data stays 8-byte aligned */
};
#define BLK_MAGIC 0x6B6C4246u   /* "FBlk" */

heap_t cc_heap, prog_heap;
bool heap_failed;

/* PSRAM: the compiler's thousands of small blocks would otherwise fill the
 * SRAM that a program's screen needs (malloc puts blocks under 14 KB there).
 * Only a small block falls back to SRAM: the SDK's malloc panics when it
 * fails, and a program asking for megabytes wants NULL to try less (DOOM). */
#define SRAM_FALLBACK_MAX (32u * 1024u)
static void *heap_alloc_cap(heap_t *h, size_t n, size_t cap) {
    heap_blk_t *b = frank_psram_malloc(sizeof *b + (cap ? cap : 1));
    if (!b && cap > n) return heap_alloc_cap(h, n, n);   /* no room for the slack: exactly n */
    /* frank_sram_malloc, not malloc: the SDK's malloc panics when it fails, and
     * a program out of memory (cc1 at -O2 on a big file) took the board to
     * safe mode and BOOTSEL instead of getting NULL */
    if (!b && n <= SRAM_FALLBACK_MAX) b = frank_sram_malloc(sizeof *b + (n ? n : 1)), cap = n;
    if (!b) {
        heap_failed = true;
        return NULL;
    }
    b->size = n, b->cap = cap, b->magic = BLK_MAGIC;
    b->prev = NULL, b->next = h->head;
    if (h->head) h->head->prev = b;
    h->head = b;
    h->bytes += n, h->blocks++;
    if (h->bytes > h->peak) h->peak = h->bytes;
    return b + 1;
}

void *heap_alloc(heap_t *h, size_t n) { return heap_alloc_cap(h, n, n); }

void *heap_calloc(heap_t *h, size_t n, size_t m) {
    if (m && n > (size_t)-1 / m) return NULL;
    void *p = heap_alloc(h, n * m);
    if (p) memset(p, 0, n * m);
    return p;
}

static heap_blk_t *blk_of(void *p) {
    heap_blk_t *b = (heap_blk_t *)p - 1;
    return b->magic == BLK_MAGIC ? b : NULL;
}

static void unlink_blk(heap_t *h, heap_blk_t *b) {
    if (b->prev) b->prev->next = b->next;
    else h->head = b->next;
    if (b->next) b->next->prev = b->prev;
    h->bytes -= b->size, h->blocks--;
    b->magic = 0;
}

void heap_free(heap_t *h, void *p) {
    if (!p) return;
    heap_blk_t *b = blk_of(p);
    if (!b) return;           /* not ours: a stray free is ignored rather than corrupting the heap */
    unlink_blk(h, b);
    free(b);
}

/* in place while it fits; a growing block gets half again as much room, so
 * one grown a little at a time (TinyCC's sections while it loads a program)
 * is copied a few times, not at every step */
void *heap_realloc(heap_t *h, void *p, size_t n) {
    if (!p) return heap_alloc(h, n);
    heap_blk_t *b = blk_of(p);
    if (!b) return NULL;
    if (n <= b->cap) {
        h->bytes += n - b->size;   /* (wraps and comes back when shrinking) */
        b->size = n;
        if (h->bytes > h->peak) h->peak = h->bytes;
        return p;
    }
    void *q = heap_alloc_cap(h, n, n + n / 2);
    if (!q) return NULL;
    memcpy(q, p, b->size < n ? b->size : n);
    heap_free(h, p);
    return q;
}

void heap_release(heap_t *h) {
    while (h->head) {
        heap_blk_t *b = h->head;
        h->head = b->next;
        b->magic = 0;
        free(b);
    }
    h->bytes = 0, h->blocks = 0;
}

/* ---- the console ---- */

/* UTF-8 arrives a byte at a time (putchar): code points are put together here */
static uint8_t u8buf[4];
static int u8len, u8need;

/* The VT100's escapes, as the PicoMite's console takes them (curl's bold, a
 * program's colours and cursor): ESC [ n;n... and a letter. SGR's colours
 * become the PC attribute's; cursor moves, J (2: clear) and K. */
static int esc_state;               /* 0 none, 1 ESC seen, 2 in ESC [ */
static int esc_par[8], esc_n;

static void sgr(void) {
    static const uint8_t pc[8] = {0, 4, 2, 6, 1, 5, 3, 7};   /* ANSI's order to the PC's */
    uint8_t a = term_get_attr();
    if (!esc_n) esc_par[esc_n++] = 0;
    for (int i = 0; i < esc_n; i++) {
        const int p = esc_par[i];
        if (p == 0) a = 0x07;
        else if (p == 1) a |= 0x08;
        else if (p == 22) a &= ~0x08;
        else if (p == 7) a = (uint8_t)((a & 0x0F) << 4 | a >> 4);
        else if (p >= 30 && p <= 37) a = (uint8_t)((a & 0xF8) | pc[p - 30]);
        else if (p == 39) a = (uint8_t)((a & 0xF8) | 7);
        else if (p >= 40 && p <= 47) a = (uint8_t)((a & 0x0F) | pc[p - 40] << 4);
        else if (p == 49) a &= 0x0F;
        else if (p >= 90 && p <= 97) a = (uint8_t)((a & 0xF0) | 8 | pc[p - 90]);
        else if (p >= 100 && p <= 107) a = (uint8_t)((a & 0x0F) | (8 | pc[p - 100]) << 4);
    }
    term_attr(a);
}

static void csi(uint8_t f) {
    int x, y, w, h;
    term_where(&x, &y);
    term_size(&w, &h);
    const int n = esc_n && esc_par[0] ? esc_par[0] : 1;
    switch (f) {
        case 'm': sgr(); break;
        case 'H': case 'f': term_goto((esc_n > 1 && esc_par[1] ? esc_par[1] : 1) - 1, n - 1); break;
        case 'A': term_goto(x, y - n); break;
        case 'B': term_goto(x, y + n); break;
        case 'C': term_goto(x + n, y); break;
        case 'D': term_goto(x - n, y); break;
        case 'G': term_goto(n - 1, y); break;
        case 'K': term_erase_line(esc_n ? esc_par[0] : 0); break;
        case 'J':
            if (esc_n && esc_par[0] == 2) term_clear();
            else if (!esc_n || esc_par[0] == 0) {    /* to the end of the screen */
                term_erase_line(0);
                for (int r = y + 1; r < h; r++) term_goto(0, r), term_erase_line(2);
                term_goto(x, y);
            }
            break;
        default: break;
    }
}

/* true if c was part of an escape */
static bool con_esc(uint8_t c) {
    if (esc_state == 0) {
        if (c != 0x1B) return false;
        esc_state = 1;
        return true;
    }
    if (esc_state == 1) {
        if (c == '[') esc_state = 2, esc_n = 0, esc_par[0] = 0;
        else esc_state = 0;          /* ESC and one more: not kept */
        return true;
    }
    if (c >= '0' && c <= '9') {
        if (!esc_n) esc_n = 1, esc_par[0] = 0;
        if (esc_n <= 8) esc_par[esc_n - 1] = esc_par[esc_n - 1] * 10 + (c - '0');
    } else if (c == ';') {
        if (!esc_n) esc_n = 1, esc_par[0] = 0;
        if (esc_n < 8) esc_par[esc_n++] = 0;
    } else if (c == '?') {
    } else {
        esc_state = 0;
        if (c >= 0x40 && c <= 0x7E) csi(c);
    }
    return true;
}

static void con_byte(uint8_t c) {
    if (con_esc(c)) return;
    if (u8need) {
        if ((c & 0xC0) == 0x80) {
            u8buf[u8len++] = c;
            if (u8len == u8need) {
                uint32_t i = 0;
                term_putc(utf8_next_n(u8buf, (uint32_t)u8len, &i));
                u8need = 0;
            }
            return;
        }
        term_putc(UTF8_BAD);
        u8need = 0;
    }
    if (c < 0x80) term_putc(c);
    else if ((c & 0xE0) == 0xC0) u8buf[0] = c, u8len = 1, u8need = 2;
    else if ((c & 0xF0) == 0xE0) u8buf[0] = c, u8len = 1, u8need = 3;
    else if ((c & 0xF8) == 0xF0) u8buf[0] = c, u8len = 1, u8need = 4;
    else term_putc(UTF8_BAD);
}

void con_write(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) con_byte((uint8_t)s[i]);
}

/* ---- the run ---- */

static jmp_buf prog_jmp;
static volatile bool running;
static int exit_code;
static uint32_t last_service;

bool prog_running(void) { return running; }
static void (*at_end)(void);
void prog_at_end(void (*fn)(void)) { at_end = fn; }
static char prog_name[FSX_PATH];
const char *prog_current(void) { return running && prog_name[0] ? prog_name : NULL; }

void prog_exit(int code) {
    if (!running) for (;;) tight_loop_contents();   /* never: the compiler's exit is tcc_pm_exit */
    exit_code = code;
    prog_main_stack();
#ifndef FRANK_HOST
    /* from a thread's stack (thread.c), which may lie above the run's: no
     * limit until the run's caller puts its own back */
    __asm volatile("movs r0, #0\nmsr msplim, r0\n" ::: "r0");
#endif
    longjmp(prog_jmp, 1);
}


static bool soft_break;
static volatile bool break_pending;
static volatile uint32_t break_since;

void prog_soft_break(bool on) { soft_break = on, break_pending = false; }
bool prog_break_pending(void) { return break_pending; }
bool prog_break_take(void) {
    const bool b = break_pending;
    break_pending = false;
    return b;
}
bool prog_break_note(void) {
    if (!soft_break) return true;
    const uint32_t t = time_us_32();
    if (break_pending && t - break_since > 2000000u) return true;
    if (!break_pending) break_pending = true, break_since = t;
    return false;
}

void prog_service(void) {
    const uint32_t t = time_us_32();
    if (t - last_service < 10000u) return;
    last_service = t;
    sys_poll();
    kbd_hotkey_run();               /* Win+F12: Setup, over whatever the program shows */
    if (running && kbd_break() && prog_break_note()) {
        term_puts("\n^C\n");
        prog_exit(-1);
    }
}

/* ---- files ---- */

#define MAX_FILES 8
typedef struct __fk_file {
    uint8_t kind;          /* 0 free, 1 console out, 2 console in, 3 file */
    uint8_t eof, err, append;
    int ungot;
    FIL f;
} PFILE;

static PFILE files[MAX_FILES];
static PFILE con_out = {.kind = 1, .ungot = -1}, con_err = {.kind = 1, .ungot = -1}, con_in = {.kind = 2, .ungot = -1};
PFILE *__fk_stdin = &con_in, *__fk_stdout = &con_out, *__fk_stderr = &con_err;
char prog_cwd[FSX_PATH] = "/";

static void close_dirs(void);
static int p_errno;

static void close_all(void) {
    for (int i = 0; i < MAX_FILES; i++)
        if (files[i].kind == 3) f_close(&files[i].f), files[i].kind = 0;
}

int prog_call_main(int (*prog_main)(int, char **), int argc, char **argv) {
    exit_code = 0, p_errno = 0;
    prog_name[0] = 0;
    if (argc > 0 && argv[0]) {
        size_t n = strlen(argv[0]);
        if (n >= sizeof prog_name) n = sizeof prog_name - 1;
        memcpy(prog_name, argv[0], n);
        prog_name[n] = 0;
    }
    running = true;
    con_in.ungot = -1, con_in.eof = 0;
    term_show_cursor(true);
    scr_fill(0, vid_rows() - 2, vid_cols(), 2, ' ', 0x07);   /* the commander's command line and keys */
    kbd_flush();                 /* keys typed before the run (and a Ctrl+C) are not for it */
    if (!setjmp(prog_jmp)) {
        guard_start();
        exit_code = prog_main(argc, argv);
    }
    guard_stop();
    running = false;
    prog_soft_break(false);
    if (at_end) {
        void (*fn)(void) = at_end;
        at_end = NULL;
        fn();
    }
    vid_gfx_end();               /* a program that left the screen in graphics */
    audio_prog_end();
#ifndef FRANK_PLAYER
    {
        extern void music_prog_end(void), sound_prog_end(void);
        music_prog_end();
        sound_prog_end();
    }
#endif
    dev_prog_end();
    tape_prog_end();
    net_prog_end();
    thread_prog_end();
    close_all();
    close_dirs();
    heap_release(&prog_heap);
    term_attr(0x07);
    term_show_cursor(true);
    if (u8need) term_putc(UTF8_BAD), u8need = 0;
    esc_state = 0;
    return exit_code;
}

static PFILE *p_fopen(const char *path, const char *mode) {
    prog_service();
    PFILE *pf = NULL;
    for (int i = 0; i < MAX_FILES; i++)
        if (!files[i].kind) { pf = &files[i]; break; }
    if (!pf) return NULL;
    BYTE m = 0;
    const bool plus = strchr(mode, '+') != NULL;
    switch (mode[0]) {
        case 'r': m = FA_READ | (plus ? FA_WRITE : 0); break;
        case 'w': m = FA_WRITE | FA_CREATE_ALWAYS | (plus ? FA_READ : 0); break;
        case 'a': m = FA_WRITE | FA_OPEN_APPEND | (plus ? FA_READ : 0); break;
        default: return NULL;
    }
    char full[FSX_PATH];
    fsx_join(prog_cwd, path, full);
    if (f_open(&pf->f, full, m) != FR_OK) return NULL;
    pf->kind = 3, pf->eof = pf->err = 0, pf->append = mode[0] == 'a', pf->ungot = -1;
    return pf;
}

static int p_fclose(PFILE *f) {
    if (!f || f->kind != 3) return -1;
    const FRESULT r = f_close(&f->f);
    f->kind = 0;
    return r == FR_OK ? 0 : -1;
}

static void line_input(void);
static char in_line[512];
static int in_pos, in_len;

static int con_getc(void) {
    if (con_in.ungot >= 0) {
        const int c = con_in.ungot;
        con_in.ungot = -1;
        return c;
    }
    if (con_in.eof) return EOF;
    if (in_pos >= in_len) line_input();
    if (in_len == 0) return EOF;                 /* Ctrl+Z or Ctrl+D */
    return (uint8_t)in_line[in_pos++];
}

/* a line from the keyboard, edited with Backspace, ended with Enter; Ctrl+Z
 * or Ctrl+D on an empty line is the end of the input */
static void line_input(void) {
    in_len = in_pos = 0;
    term_show_cursor(true);
    for (;;) {
        kbd_key_t k;
        sys_key(&k, -1);
        if (k.code == KEY_BREAK || (k.code == 'c' && (k.mods & KMOD_CTRL))) {
            term_puts("^C\n");
            prog_exit(-1);
        }
        if (k.code == KEY_ENTER) {
            term_putc('\n');
            in_line[in_len++] = '\n';
            return;
        }
        if ((k.code == 'z' || k.code == 'd') && (k.mods & KMOD_CTRL) && in_len == 0) {
            term_puts("^Z\n");
            con_in.eof = 1;
            return;
        }
        if (k.code == KEY_BS && in_len > 0) {
            do in_len--;
            while (in_len > 0 && ((uint8_t)in_line[in_len] & 0xC0) == 0x80);
            term_puts("\b \b");
            continue;
        }
        if (KEY_IS_CHAR(k.code) && !(k.mods & (KMOD_CTRL | KMOD_ALT)) && in_len < (int)sizeof in_line - 5) {
            char u[4];
            const int n = utf8_put(k.code, u);
            memcpy(in_line + in_len, u, (size_t)n);
            in_len += n;
            term_putc(k.code);
        }
    }
}

static size_t p_fwrite(const void *p, size_t size, size_t n, PFILE *f) {
    prog_service();
    if (!f || !size) return 0;
    if (f->kind == 1) {
        con_write(p, size * n);
        return n;
    }
    if (f->kind != 3) return 0;
    if (f->append) f_lseek(&f->f, f_size(&f->f));
    UINT w = 0;
    if (f_write(&f->f, p, (UINT)(size * n), &w) != FR_OK) f->err = 1;
    return w / size;
}

static size_t p_fread(void *p, size_t size, size_t n, PFILE *f) {
    prog_service();
    if (!f || !size) return 0;
    if (f->kind == 2) {
        size_t i = 0;
        for (; i < size * n; i++) ((char *)p)[i] = (char)con_getc();
        return n;
    }
    if (f->kind != 3) return 0;
    UINT r = 0;
    uint8_t *d = p;
    size_t want = size * n;
    if (f->ungot >= 0 && want) *d++ = (uint8_t)f->ungot, f->ungot = -1, want--, r = 1;
    UINT got = 0;
    if (want && f_read(&f->f, d, (UINT)want, &got) != FR_OK) f->err = 1;
    r += got;
    if (r < size * n) f->eof = 1;
    return r / size;
}

static int p_fgetc(PFILE *f) {
    if (!f) return EOF;
    if (f->kind == 2) return con_getc();
    if (f->kind != 3) return EOF;
    if (f->ungot >= 0) {
        const int c = f->ungot;
        f->ungot = -1;
        return c;
    }
    uint8_t c;
    UINT r = 0;
    prog_service();
    if (f_read(&f->f, &c, 1, &r) != FR_OK || !r) {
        f->eof = 1;
        return EOF;
    }
    return c;
}

static int p_ungetc(int c, PFILE *f) {
    if (!f || c == EOF) return EOF;
    f->ungot = c & 255;
    f->eof = 0;
    return c;
}

static char *p_fgets(char *s, int n, PFILE *f) {
    int i = 0;
    while (i < n - 1) {
        const int c = p_fgetc(f);
        if (c == EOF) break;
        s[i++] = (char)c;
        if (c == '\n') break;
    }
    if (!i) return NULL;
    s[i] = 0;
    return s;
}

static int p_fputc(int c, PFILE *f) {
    const char ch = (char)c;
    return p_fwrite(&ch, 1, 1, f) == 1 ? (c & 255) : EOF;
}
static int p_fputs(const char *s, PFILE *f) { return p_fwrite(s, 1, strlen(s), f) == strlen(s) ? 0 : EOF; }
static int p_putchar(int c) { return p_fputc(c, &con_out); }
static int p_puts(const char *s) { return p_fputs(s, &con_out) == EOF ? EOF : p_fputc('\n', &con_out); }
static int p_getchar(void) { return p_fgetc(&con_in); }

static int p_vfprintf(PFILE *f, const char *fmt, va_list ap) {
    char buf[256];
    va_list ap2;
    va_copy(ap2, ap);
    const int n = vsnprintf(buf, sizeof buf, fmt, ap);
    if (n < 0) {
        va_end(ap2);
        return n;
    }
    if (n < (int)sizeof buf) p_fwrite(buf, 1, (size_t)n, f);
    else {
        char *big = malloc((size_t)n + 1);
        if (big) {
            vsnprintf(big, (size_t)n + 1, fmt, ap2);
            p_fwrite(big, 1, (size_t)n, f);
            free(big);
        }
    }
    va_end(ap2);
    return n;
}
static int p_fprintf(PFILE *f, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = p_vfprintf(f, fmt, ap);
    va_end(ap);
    return n;
}
static int p_vprintf(const char *fmt, va_list ap) { return p_vfprintf(&con_out, fmt, ap); }
static int p_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = p_vfprintf(&con_out, fmt, ap);
    va_end(ap);
    return n;
}
static int p_sprintf(char *s, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = vsprintf(s, fmt, ap);
    va_end(ap);
    return n;
}
static int p_snprintf(char *s, size_t m, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(s, m, fmt, ap);
    va_end(ap);
    return n;
}
static int p_vsnprintf(char *s, size_t m, const char *fmt, va_list ap) { return vsnprintf(s, m, fmt, ap); }
static int p_vsprintf(char *s, const char *fmt, va_list ap) { return vsprintf(s, fmt, ap); }

static int p_fseek(PFILE *f, long off, int whence) {
    if (!f || f->kind != 3) return -1;
    FSIZE_t base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? f_tell(&f->f) : f_size(&f->f);
    f->ungot = -1, f->eof = 0;
    return f_lseek(&f->f, base + (FSIZE_t)off) == FR_OK ? 0 : -1;
}
static long p_ftell(PFILE *f) { return f && f->kind == 3 ? (long)f_tell(&f->f) - (f->ungot >= 0) : -1; }
static void p_rewind(PFILE *f) { p_fseek(f, 0, SEEK_SET); }
static int p_feof(PFILE *f) { return f ? f->eof : 1; }
static int p_ferror(PFILE *f) { return f ? f->err : 1; }
static int p_fflush(PFILE *f) { return f && f->kind == 3 ? (f_sync(&f->f) == FR_OK ? 0 : -1) : 0; }

static int p_remove(const char *path) {
    char full[FSX_PATH];
    fsx_join(prog_cwd, path, full);
    return f_unlink(full) == FR_OK ? 0 : -1;
}
static int p_rename(const char *a, const char *b) {
    char fa[FSX_PATH], fb[FSX_PATH];
    fsx_join(prog_cwd, a, fa);
    fsx_join(prog_cwd, b, fb);
    return f_rename(fa, fb) == FR_OK ? 0 : -1;
}

/* POSIX's stat, mkdir and directories (src/cc/include/sys/stat.h, dirent.h) */
struct p_stat {
    long st_size;
    int st_mode;            /* 0040000 a directory, 0100000 a file */
    long long st_mtime;     /* seconds since 1970, the card's local time */
};
static int p_stat(const char *path, struct p_stat *st) {
    char full[FSX_PATH];
    fsx_join(prog_cwd, path, full);
    FILINFO fi;
    if (fsx_is_root(full)) {
        if (!fsx_drive_ready(fsx_drive(full))) return -1;
        if (st) st->st_size = 0, st->st_mode = 0040000, st->st_mtime = 0;
        return 0;
    }
    if (f_stat(full, &fi) != FR_OK) return -1;
    if (st) {
        st->st_size = (long)fi.fsize;
        st->st_mode = (fi.fattrib & AM_DIR) ? 0040000 : 0100000;
        /* FAT's date and time to seconds since 1970 */
        static const int cum[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
        const int y = 1980 + (fi.fdate >> 9), m = ((fi.fdate >> 5) & 15) - 1, d = fi.fdate & 31;
        long long days = (long long)(y - 1970) * 365 + (y - 1969) / 4 + cum[m < 0 || m > 11 ? 0 : m] + d - 1;
        if (m > 1 && (y % 4) == 0) days++;
        st->st_mtime = days * 86400 + (fi.ftime >> 11) * 3600 + ((fi.ftime >> 5) & 63) * 60 + (fi.ftime & 31) * 2;
    }
    return 0;
}
static int p_mkdir(const char *path, int mode) {
    (void)mode;
    char full[FSX_PATH];
    fsx_join(prog_cwd, path, full);
    return f_mkdir(full) == FR_OK ? 0 : -1;
}

#define MAX_DIRS 4
struct p_dirent {
    char d_name[256];
    unsigned char d_type;   /* 4 a directory, 8 a file */
    long d_size;
};
typedef struct {
    bool used;
    FFDIR d;
    struct p_dirent e;
} PDIR;
static PDIR dirs[MAX_DIRS];
static PDIR *p_opendir(const char *path) {
    char full[FSX_PATH];
    fsx_join(prog_cwd, path, full);
    for (int i = 0; i < MAX_DIRS; i++)
        if (!dirs[i].used) {
            if (f_opendir(&dirs[i].d, full) != FR_OK) return NULL;
            dirs[i].used = true;
            return &dirs[i];
        }
    return NULL;
}
static struct p_dirent *p_readdir(PDIR *d) {
    prog_service();
    FILINFO fi;
    if (!d || !d->used || f_readdir(&d->d, &fi) != FR_OK || !fi.fname[0]) return NULL;
    snprintf(d->e.d_name, sizeof d->e.d_name, "%s", fi.fname);
    d->e.d_type = (fi.fattrib & AM_DIR) ? 4 : 8;
    d->e.d_size = (long)fi.fsize;
    return &d->e;
}
static int p_closedir(PDIR *d) {
    if (!d || !d->used) return -1;
    f_closedir(&d->d);
    d->used = false;
    return 0;
}
/* <errno.h>'s errno (declared above) and a little of <unistd.h> */
static int p_unlink(const char *path) { return p_remove(path); }
static int p_rmdir(const char *path) { return p_remove(path); }      /* FatFs: an empty directory goes too */
static int p_access(const char *path, int mode) {
    (void)mode;
    return p_stat(path, NULL);
}
/* the run's current directory (relative names are from it) */
static int p_chdir(const char *path) {
    char full[FSX_PATH];
    fsx_join(prog_cwd, path, full);
    if (!fsx_is_dir(full)) {
        p_errno = 2;
        return -1;
    }
    strcpy(prog_cwd, full);
    return 0;
}
static char *p_getcwd(char *buf, size_t n) {
    if (!buf || strlen(prog_cwd) >= n) return NULL;
    strcpy(buf, prog_cwd);
    return buf;
}
static int p_isatty(int fd) { return fd >= 0 && fd <= 2; }
/* no environment: a few names programs look for */
static char *p_getenv(const char *name) {
    if (!name) return NULL;
    if (!strcmp(name, "HOME")) return "/";
    if (!strcmp(name, "TMPDIR") || !strcmp(name, "TMP") || !strcmp(name, "TEMP")) return "/frankdev/tmp";
    return NULL;
}
static int p_system(const char *cmd) { return cmd ? -1 : 0; }
static void fk_sleep_ms(unsigned ms);
static unsigned p_sleep(unsigned s) {
    fk_sleep_ms(s * 1000);
    return 0;
}
static int p_usleep(unsigned long us) {
    fk_sleep_ms((unsigned)((us + 999) / 1000));
    return 0;
}

static void close_dirs(void) {
    for (int i = 0; i < MAX_DIRS; i++)
        if (dirs[i].used) f_closedir(&dirs[i].d), dirs[i].used = false;
}

/* ---- memory, process ---- */

static void *p_malloc(size_t n) { return heap_alloc(&prog_heap, n); }
static void *p_calloc(size_t n, size_t m) { return heap_calloc(&prog_heap, n, m); }
static void *p_realloc(void *p, size_t n) { return heap_realloc(&prog_heap, p, n); }
static void p_free(void *p) { heap_free(&prog_heap, p); }
static char *p_strdup(const char *s) {
    const size_t n = strlen(s) + 1;
    char *d = p_malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}
static void p_exit(int code) { prog_exit(code); }
static void p_abort(void) {
    term_puts("\nabort()\n");
    prog_exit(-2);
}
static void p_assert_fail(const char *expr, const char *file, int line) {
    term_printf("\n%s:%d: assertion failed: %s\n", file, line, expr);
    prog_exit(-3);
}

/* time: seconds since 1970 of the wall clock (its local time), -1 without one */
static long long p_time(long long *t) {
    frank_rtc_time_t c;
    long long v = -1;
    if (clock_now(&c)) {
        static const int cum[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
        const int y = c.year, m = c.mon - 1;
        long long days = (long long)(y - 1970) * 365 + (y - 1969) / 4 + cum[m] + c.day - 1;
        if (m > 1 && (y % 4) == 0) days++;
        v = days * 86400 + c.hour * 3600 + c.min * 60 + c.sec;
    }
    if (t) *t = v;
    return v;
}
static unsigned long p_clock(void) { return to_ms_since_boot(get_absolute_time()); }
/* the clock's seconds, and microseconds counted from when they last changed */
static int p_gettimeofday(long long *tv, void *tz) {
    (void)tz;
    static long long last_s;
    static uint64_t last_us;
    const long long s = p_time(NULL);
    const uint64_t now = time_us_64();
    if (s != last_s) last_s = s, last_us = now;
    if (tv) {
        tv[0] = s < 0 ? (long long)(now / 1000000) : s;
        ((long *)tv)[2] = s < 0 ? (long)(now % 1000000) : (long)((now - last_us) % 1000000);
    }
    return 0;
}

/* ---- the fk API (the first part: text, keys, time) ---- */

static void fk_yield(void) {
    prog_service();
    thread_yield();
}
static int fk_break_requested(void) { return kbd_break(); }

/* where a script failed, from an interpreter (src/lang): "file:line: text",
 * as the IDE's Messages pane reads TinyCC's and Lua's */
static char error_at[200];
static void fk_error_at(const char *file, int line, const char *msg) {
    if (line > 0) snprintf(error_at, sizeof error_at, "%s:%d: %s", file ? file : "?", line, msg ? msg : "error");
    else snprintf(error_at, sizeof error_at, "%s", msg ? msg : "error");
}
const char *prog_error_at(void) { return error_at; }
void prog_error_clear(void) { error_at[0] = 0; }
/* any of the firmware's functions for programs, by name (BBC BASIC's SYS) */
static void *fk_sym(const char *name) { return name ? exports_lookup(name) : NULL; }

static unsigned long long fk_time_us(void) { return time_us_64(); }
static void fk_sleep_ms(unsigned ms) {
    const uint64_t end = time_us_64() + (uint64_t)ms * 1000;
    while (time_us_64() < end) {
        prog_service();
        thread_yield();             /* a thread that sleeps gives way at once */
        if (time_us_64() < end) busy_wait_us_32(200);
    }
}
typedef struct {
    unsigned code;
    unsigned char mods, hid, pad[2];
} fk_key_t;
static int fk_key_get(fk_key_t *k) {
    prog_service();
    thread_tick();                  /* (a loop that polls the keys takes turns too) */
    kbd_key_t e;
    if (!kbd_get(&e)) return 0;
    if (k) k->code = e.code, k->mods = e.mods, k->hid = e.hid;
    return 1;
}
static void fk_key_wait(fk_key_t *k) {
    kbd_key_t e;
    for (;;) {
        prog_service();
        thread_yield();
        if (sys_key(&e, 10)) break;
    }
    if (k) k->code = e.code, k->mods = e.mods, k->hid = e.hid;
}
static int fk_text_cols(void) { return vid_cols(); }
static int fk_text_rows(void) { return vid_rows(); }
static void fk_text_put(int x, int y, unsigned cp, int attr) { scr_put(x, y, cp, (uint8_t)attr); }
static int fk_text_puts(int x, int y, const char *s, int attr) { return scr_puts(x, y, s, (uint8_t)attr); }
static void fk_text_fill(int x, int y, int w, int h, unsigned cp, int attr) { scr_fill(x, y, w, h, cp, (uint8_t)attr); }
static void fk_text_attr(int attr) { term_attr((uint8_t)attr); }
/* a program that places text takes the whole screen for printf too */
static void fk_text_goto(int x, int y) {
    term_window(0, 0, vid_cols(), vid_rows());
    term_goto(x, y);
}
/* a window printf writes, wraps and scrolls in (Turbo Pascal's Window);
 * w or h 0: the whole screen. The cursor goes to its corner. */
static void fk_text_window(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) term_window(0, 0, vid_cols(), vid_rows());
    else term_window(x, y, w, h);
}
/* the cursor inside the window (fk_text_goto takes the whole screen back) */
static void fk_text_at(int x, int y) { term_goto(x, y); }
/* where printf writes next, inside the window (Turbo Pascal's WhereX, WhereY) */
static void fk_text_where(int *x, int *y) {
    int cx, cy;
    term_where(&cx, &cy);
    if (x) *x = cx;
    if (y) *y = cy;
}
static void fk_text_clear(int attr) {
    term_window(0, 0, vid_cols(), vid_rows());
    term_attr((uint8_t)attr);
    term_clear();
}
static void fk_text_cursor(int on) { term_show_cursor(on != 0); }
static void fk_color(int i, unsigned rgb) { vid_set_color(i, rgb); }

/* keys held: every key going down and up */
typedef struct {
    unsigned char hid, down, mods, pad;
} fk_keyev_t;
static int fk_key_event(fk_keyev_t *e) {
    prog_service();
    kbd_raw_t r;
    if (!kbd_raw_get(&r)) return 0;
    if (e) e->hid = r.hid, e->down = r.down, e->mods = r.mods;
    return 1;
}

static void fk_gfx_palette(int i, unsigned rgb) { vid_gfx_palette(i, rgb); }
static void fk_gfx_vsync(void) {
    const uint32_t f = vid_frame();
    while (vid_frame() == f) prog_service(), thread_yield();
}
static unsigned fk_frame_count(void) { return vid_frame(); }

/* ---- the same C library for firmware code that runs as a program (Lua) ---- */
PFILE *pf_stdin(void) { return __fk_stdin; }
PFILE *pf_stdout(void) { return __fk_stdout; }
PFILE *pf_stderr(void) { return __fk_stderr; }
PFILE *pf_open(const char *path, const char *mode) { return p_fopen(path, mode); }
PFILE *pf_reopen(const char *path, const char *mode, PFILE *f) {
    (void)path, (void)mode;                 /* files are binary already */
    return f;
}
int pf_close(PFILE *f) { return p_fclose(f); }
size_t pf_read(void *p, size_t size, size_t n, PFILE *f) { return p_fread(p, size, n, f); }
size_t pf_write(const void *p, size_t size, size_t n, PFILE *f) { return p_fwrite(p, size, n, f); }
int pf_getc(PFILE *f) { return p_fgetc(f); }
int pf_ungetc(int c, PFILE *f) { return p_ungetc(c, f); }
char *pf_gets(char *s, int n, PFILE *f) { return p_fgets(s, n, f); }
int pf_putc(int c, PFILE *f) { return p_fputc(c, f); }
int pf_puts(const char *s, PFILE *f) { return p_fputs(s, f); }
int pf_seek(PFILE *f, long off, int whence) { return p_fseek(f, off, whence); }
long pf_tell(PFILE *f) { return p_ftell(f); }
int pf_flush(PFILE *f) { return p_fflush(f); }
int pf_eof(PFILE *f) { return p_feof(f); }
int pf_error(PFILE *f) { return p_ferror(f); }
void pf_clearerr(PFILE *f) {
    if (f) f->eof = f->err = 0;
}
int pf_vprintf(PFILE *f, const char *fmt, va_list ap) { return p_vfprintf(f, fmt, ap); }
int pf_printf(PFILE *f, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = p_vfprintf(f, fmt, ap);
    va_end(ap);
    return n;
}
int pf_remove(const char *path) { return p_remove(path); }
int pf_rename(const char *a, const char *b) { return p_rename(a, b); }
long long pf_time(long long *t) { return p_time(t); }
unsigned long pf_clock(void) { return p_clock(); }

/* ---- the table (exports.c includes it: one place for names and functions) ---- */
/* setjmp/longjmp for programs: r4-r11, sp, lr and the FPU's d8-d15 (26 words,
 * <setjmp.h>); the desktop build runs no programs */
#ifndef FRANK_HOST
__asm__(".syntax unified\n.thumb\n.text\n.align 1\n"
        ".global fk_setjmp\n.type fk_setjmp, %function\n.thumb_func\nfk_setjmp:\n"
        " mov ip, sp\n stmia r0!, {r4-r11, ip, lr}\n vstmia r0!, {d8-d15}\n movs r0, #0\n bx lr\n"
        ".global fk_longjmp\n.type fk_longjmp, %function\n.thumb_func\nfk_longjmp:\n"
        " ldmia r0!, {r4-r11, ip, lr}\n vldmia r0!, {d8-d15}\n mov sp, ip\n movs r0, r1\n it eq\n moveq r0, #1\n bx lr\n");
extern void fk_setjmp(void), fk_longjmp(void);
#else
static void fk_setjmp(void) {}
static void fk_longjmp(void) {}
#endif

#define PROG_EXPORTS                                                                                    \
    X("printf", p_printf) X("vprintf", p_vprintf) X("fprintf", p_fprintf) X("vfprintf", p_vfprintf)     \
    X("sprintf", p_sprintf) X("snprintf", p_snprintf) X("vsprintf", p_vsprintf) X("vsnprintf", p_vsnprintf) \
    X("puts", p_puts) X("putchar", p_putchar) X("fputs", p_fputs) X("fputc", p_fputc) X("putc", p_fputc) \
    X("getchar", p_getchar) X("fgetc", p_fgetc) X("getc", p_fgetc) X("ungetc", p_ungetc) X("fgets", p_fgets) \
    X("fopen", p_fopen) X("fclose", p_fclose) X("fread", p_fread) X("fwrite", p_fwrite)                 \
    X("fseek", p_fseek) X("ftell", p_ftell) X("rewind", p_rewind) X("feof", p_feof) X("ferror", p_ferror) \
    X("fflush", p_fflush) X("remove", p_remove) X("rename", p_rename)                                   \
    X("errno", &p_errno) X("unlink", p_unlink) X("rmdir", p_rmdir) X("access", p_access) X("sleep", p_sleep)    \
    X("chdir", p_chdir) X("getcwd", p_getcwd) X("isatty", p_isatty) X("getenv", p_getenv) X("system", p_system) \
    X("usleep", p_usleep) X("stat", p_stat) X("mkdir", p_mkdir) X("opendir", p_opendir) X("readdir", p_readdir) X("closedir", p_closedir)                                   \
    X("__fk_stdin", &__fk_stdin) X("__fk_stdout", &__fk_stdout) X("__fk_stderr", &__fk_stderr)          \
    X("malloc", p_malloc) X("calloc", p_calloc) X("realloc", p_realloc) X("free", p_free)               \
    X("setjmp", fk_setjmp) X("longjmp", fk_longjmp) X("strdup", p_strdup) X("exit", p_exit) X("abort", p_abort) X("__fk_assert_fail", p_assert_fail)    \
    X("time", p_time) X("clock", p_clock) X("gettimeofday", p_gettimeofday)                                                              \
    X("fk_yield", fk_yield) X("fk_break_requested", fk_break_requested) X("fk_time_us", fk_time_us)      \
    X("fk_error_at", fk_error_at) X("fk_sym", fk_sym)                                                   \
    X("fk_sleep_ms", fk_sleep_ms) X("fk_key_get", fk_key_get) X("fk_key_wait", fk_key_wait)             \
    X("fk_text_cols", fk_text_cols) X("fk_text_rows", fk_text_rows) X("fk_text_put", fk_text_put)       \
    X("fk_text_puts", fk_text_puts) X("fk_text_fill", fk_text_fill) X("fk_text_attr", fk_text_attr)     \
    X("fk_text_goto", fk_text_goto) X("fk_text_where", fk_text_where) X("fk_text_window", fk_text_window) X("fk_text_at", fk_text_at) X("fk_text_clear", fk_text_clear) X("fk_text_cursor", fk_text_cursor) \
    X("fk_color", fk_color) X("fk_key_event", fk_key_event)                \
    X("fk_gfx_palette", fk_gfx_palette) X("fk_gfx_vsync", fk_gfx_vsync) X("fk_frame_count", fk_frame_count)

#define X(n, f) {n, (void *)(f)},
const struct { const char *name; void *addr; } prog_exports[] = {PROG_EXPORTS};
#undef X
const unsigned prog_exports_n = sizeof prog_exports / sizeof prog_exports[0];
