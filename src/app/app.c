/*
 * frank-dev — the PicoMite's loadable programs (see app.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A .app is a 64-byte header, the program as linked at 0x11000000 (the bottom
 * of the PSRAM) and the words to adjust when it lands elsewhere; a version 2
 * header adds an SRAM part, code and data copied into a block of SRAM for the
 * run. Written from pmimg.h's description (third_party/picomite, MIT): the
 * PicoMite's own loader is under MMBasic's licence and is not used.
 *
 * The program runs as any program here (cc_run_native: its screen, files and
 * sound put back at the end) in one block of PSRAM: its image, its .bss, then
 * its heap to the end of the block. It calls the firmware through the
 * services table below, the PicoMite's, on frank-dev's own parts:
 *   - the console: the text screen (and the USB console's log, a line at a time);
 *   - files: A:, B: and C: are the card, D: the USB stick (fsx_join);
 *   - the display: MODE 1 640x480x1, 2 320x240x4, 3 640x480x4, 4 320x240
 *     RGB555, 5 320x240x8 (vid.h, in the PicoMite's pixel order);
 *   - keys as held (HID usages from kbd_raw), pads, the mouse;
 *   - sound: its fill() called from the guard's timer (api/audio.c);
 *   - the expansion header's pins, I2C and SPI (api/dev.c's fk_*);
 *   - the network: the ESP module's TCP and UDP sockets (net/net.h).
 * Ctrl+C is the program's to see (poll() returns 1); one it leaves alone for
 * 2 s, then another Ctrl+Break, ends it anyway (prog_soft_break).
 */
#include "app.h"

#ifdef FRANK_HOST
/* the desktop build: no Thumb code runs there */
#include "term/term.h"
bool app_is_app(const char *path) { (void)path; return false; }
int app_run(const char *cwd, int argc, char **argv) {
    (void)cwd, (void)argc, (void)argv;
    term_puts("PicoMite programs run on the board, not in the desktop build\n");
    return -1;
}
#else

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "api/audio.h"
#include "api/guard.h"
#include "api/prog.h"
#include "cc/cc.h"
#include "ff.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "fs/fsx.h"
#include "kbd/kbd.h"
#include "net/net.h"
#include "pmdouble.h"
#include "pmimg.h"
#include "sys/clock.h"
#include "sys/sys.h"
#include "term/term.h"
#include "video/vid.h"
#include "hardware/clocks.h"
#include "pico/stdlib.h"

#define API_VERSION   1
#define PSRAM_KEEP    (512u * 1024u)    /* PSRAM left to the firmware: a screen, the services' blocks */
#define CHUNK         4096u             /* the file read through SRAM this much at a time */
#define NBLOCKS       64
#define NFILES        8
#define NDIRS         4
#define NSOCKS        8
#define STACK_MARGIN  (16u * 1024u)     /* on top of what it asks: the firmware's calls and interrupts use its stack too */

/* ---- the run's state ---- */

typedef struct {
    bool used;
    FIL f;
    DWORD *cltbl;                       /* fast seek's cluster map, or NULL */
} afile_t;
typedef struct {
    bool used;
    FFDIR d;
} adir_t;
typedef struct {
    bool used;
    int type;                           /* 1 TCP, 2 UDP */
    int id;                             /* net.h's socket, -1 none yet */
    int port;                           /* bound (UDP) */
    uint8_t peer[4];
    int peer_port;
} asock_t;

static struct {
    uint8_t *area;                      /* the PSRAM block: image, .bss, heap */
    uint8_t *base;                      /* the image in it */
    uint32_t area_size;
    uint8_t *sram;                      /* the SRAM part's block, or NULL */
    uint8_t *stack;                     /* a stack of its own, or NULL (the compiler's) */
    uint32_t stack_size;
    void *block[NBLOCKS];               /* alloc's */
    afile_t file[NFILES];
    adir_t dir[NDIRS];
    asock_t sock[NSOCKS];
    char cwd[FSX_PATH];
    char err[64];                       /* io_error's */
    bool screen;                        /* the console drawn on the screen */
    bool gfx;                           /* it set a mode */
    int mx, my, mb, mwheel;             /* the mouse, kept within the screen */
    bool mouse_seen;
    uint8_t mods;                       /* USB modifier bits */
    uint8_t held[6];                    /* HID usages held, oldest first */
    uint32_t wd_ms, wd_at;              /* its WATCHDOG, 0: off */
    char line[160];                     /* the console's log, a line at a time */
    int line_n;
    cmm2img_start start;
    jmp_buf leave;
    int code;
    char *argv[24];
} A FRANK_PSRAM_BSS;   /* (SRAM is what a program's SRAM part and screen need) */

static void set_err(const char *m) { snprintf(A.err, sizeof A.err, "%s", m); }
static int fr(FRESULT r) {
    if (r == FR_OK) return 0;
    set_err(fsx_error(r));
    return -(int)r;
}

/* ---- the console ---- */

static void log_flush(void) {
    if (A.line_n) printf("%.*s\n", A.line_n, A.line);
    A.line_n = 0;
}

static void s_con_putc(int c) {
    const char ch = (char)c;
    if (A.screen) con_write(&ch, 1);
    if (c == '\n') log_flush();
    else if (c != '\r') {
        A.line[A.line_n++] = ch;
        if (A.line_n == (int)sizeof A.line) log_flush();
    }
}

static void s_con_puts(const char *s) {
    while (*s) s_con_putc((uint8_t)*s++);
}

static void s_con_screen(int on) { A.screen = on != 0; }

/* MMBasic's key codes */
enum {
    MM_UP = 0x80, MM_DOWN, MM_LEFT, MM_RIGHT, MM_INSERT, MM_HOME = 0x86, MM_END, MM_PUP, MM_PDOWN,
    MM_ALT = 0x8B, MM_F1 = 0x91, MM_PRTSC = 0x9D, MM_DEL = 0x7F,
};

static int mm_code(const kbd_key_t *k) {
    const uint32_t c = k->code;
    if ((k->mods & KMOD_CTRL) && c >= 'a' && c <= 'z') return (int)(c - 'a' + 1);
    if (c < 0x80) return (int)c;
    switch (c) {
        case KEY_UP: return MM_UP;
        case KEY_DOWN: return MM_DOWN;
        case KEY_LEFT: return MM_LEFT;
        case KEY_RIGHT: return MM_RIGHT;
        case KEY_HOME: return MM_HOME;
        case KEY_END: return MM_END;
        case KEY_PGUP: return MM_PUP;
        case KEY_PGDN: return MM_PDOWN;
        case KEY_INS: return MM_INSERT;
        case KEY_DEL: return MM_DEL;
        case KEY_PRTSC: return MM_PRTSC;
        default: break;
    }
    if (c >= KEY_F1 && c <= KEY_F12) return (int)(MM_F1 + (c - KEY_F1));
    return -1;                          /* a letter beyond ASCII: MMBasic has none */
}

static void keys_pump(void);
static int s_con_getc(void) {
    keys_pump();
    kbd_key_t k;
    while (kbd_get(&k)) {
        const int c = mm_code(&k);
        if (c >= 0) return c;
    }
    return -1;
}

/* ---- time and the system ---- */

static uint64_t s_micros(void) { return time_us_64(); }

static void s_delay_us(uint32_t us) {
    const uint64_t end = time_us_64() + us;
    while (time_us_64() < end) {
        frank_watchdog_feed();
        const uint64_t left = end - time_us_64();
        busy_wait_us_32(left > 50000 ? 50000 : (uint32_t)left);
    }
}

static void s_datetime(int t[6]) {
    frank_rtc_time_t c;
    if (!clock_now(&c)) c = (frank_rtc_time_t){2000, 1, 1, 0, 0, 0};
    t[0] = c.year, t[1] = c.mon, t[2] = c.day, t[3] = c.hour, t[4] = c.min, t[5] = c.sec;
}

static int s_datetime_set(const int t[6]) {
    static const uint8_t mdays[12] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (t[0] < 2000 || t[0] > 2099 || t[1] < 1 || t[1] > 12 || t[2] < 1 || t[2] > mdays[t[1] - 1] ||
        (t[1] == 2 && t[2] == 29 && t[0] % 4) || t[3] < 0 || t[3] > 23 || t[4] < 0 || t[4] > 59 || t[5] < 0 ||
        t[5] > 59)
        return -3;
    const frank_rtc_time_t c = {(uint16_t)t[0], (uint8_t)t[1], (uint8_t)t[2], (uint8_t)t[3], (uint8_t)t[4],
                                (uint8_t)t[5]};
    return clock_set(&c) ? 0 : 1;
}

static void s_watchdog(int ms) {
    A.wd_ms = ms > 0 ? (uint32_t)ms : 0;
    A.wd_at = time_us_32();
}

static int s_poll(void) {
    sys_poll();
    kbd_hotkey_run();
    keys_pump();
    if (kbd_break() && prog_break_note()) {
        term_puts("\n^C\n");
        prog_exit(-1);
    }
    if (A.wd_ms && time_us_32() - A.wd_at > A.wd_ms * 1000u) {
        printf("app: its watchdog ran out: restarting\n");
        frank_reboot(false);
    }
    return prog_break_pending();
}

static void s_leave(int code) {
    A.code = code;
    prog_main_stack();                  /* (off the process stack: see call_on_psp) */
    longjmp(A.leave, 1);
}

static uint32_t s_cpu_hz(void) { return clock_get_hz(clk_sys); }

static int s_break_take(void) {
    if (kbd_break()) prog_break_note();
    return prog_break_take();
}

/* a block for the program, zeroed: small ones from the SRAM, as MMBasic's heap is */
static void *s_alloc(uint32_t size) {
    int i = 0;
    while (i < NBLOCKS && A.block[i]) i++;
    if (i == NBLOCKS || !size || size > 0x7FFFFFFF) return NULL;
    void *p = NULL;
    if (size <= 16384 && size + 32768 <= frank_sram_free()) p = frank_sram_malloc(size);
    if (!p) p = frank_psram_malloc(size);
    if (!p) return NULL;
    memset(p, 0, size);
    return A.block[i] = p;
}

static void s_release(void *p) {
    for (int i = 0; i < NBLOCKS; i++)
        if (p && A.block[i] == p) free(p), A.block[i] = NULL;
}

static void *s_mem_copy(void *d, const void *s, size_t n) { return memcpy(d, s, n); }
static void *s_mem_fill(void *d, int c, size_t n) { return memset(d, c, n); }
static void *s_mem_move(void *d, const void *s, size_t n) { return memmove(d, s, n); }
static const char *s_io_error(void) { return A.err; }
static uint32_t s_psram_size(void) { return (uint32_t)frank_psram_size(); }

/* ---- files ---- */

static void path_of(const char *name, char *out) { fsx_join(A.cwd, name, out); }

static int s_file_open(const char *name, int mode) {
    int h = 0;
    while (h < NFILES && A.file[h].used) h++;
    if (h == NFILES) return fr(FR_TOO_MANY_OPEN_FILES);
    BYTE m = 0;
    if (mode & CMM2_O_READ) m |= FA_READ;
    if (mode & CMM2_O_WRITE) {
        m |= FA_WRITE;
        if (mode & CMM2_O_APPEND) m |= FA_OPEN_APPEND;
        else if (mode & CMM2_O_CREATE) m |= FA_CREATE_ALWAYS;
    }
    if (!m) return fr(FR_INVALID_PARAMETER);
    char p[FSX_PATH];
    path_of(name, p);
    afile_t *f = &A.file[h];
    const FRESULT r = f_open(&f->f, p, m);
    if (r != FR_OK) return fr(r);
    f->used = true, f->cltbl = NULL;
    /* a file read as it is: its clusters mapped (FatFs's fast seek), so a seek
     * is found in the map rather than by walking the FAT (Doom's WAD) */
    if (!(m & FA_WRITE)) {
        DWORD n = 64;
        for (int tries = 0; tries < 2 && !f->cltbl; tries++) {
            DWORD *t = frank_sram_malloc(n * sizeof(DWORD));
            if (!t) break;
            t[0] = n;
            f->f.cltbl = t;
            if (f_lseek(&f->f, CREATE_LINKMAP) == FR_OK) f->cltbl = t;
            else {
                f->f.cltbl = NULL;
                n = t[0];
                free(t);
            }
        }
    }
    return h;
}

static afile_t *fh(int h) { return h >= 0 && h < NFILES && A.file[h].used ? &A.file[h] : NULL; }

static void file_drop(afile_t *f) {
    f_close(&f->f);
    if (f->cltbl) free(f->cltbl), f->cltbl = NULL;
    f->used = false;
}

static int s_file_close(int h) {
    afile_t *f = fh(h);
    if (!f) return fr(FR_INVALID_OBJECT);
    const FRESULT r = f_close(&f->f);
    if (f->cltbl) free(f->cltbl), f->cltbl = NULL;
    f->used = false;
    return fr(r);
}

static int32_t s_file_read(int h, void *buf, uint32_t n) {
    afile_t *f = fh(h);
    if (!f) return fr(FR_INVALID_OBJECT);
    UINT got = 0;
    const FRESULT r = f_read(&f->f, buf, n, &got);
    return r == FR_OK ? (int32_t)got : fr(r);
}

/* a write, a seek beyond the end or a truncate cannot go with the map */
static void unmap(afile_t *f) {
    if (!f->cltbl) return;
    f->f.cltbl = NULL;
    free(f->cltbl);
    f->cltbl = NULL;
}

static int32_t s_file_write(int h, const void *buf, uint32_t n) {
    afile_t *f = fh(h);
    if (!f) return fr(FR_INVALID_OBJECT);
    unmap(f);
    UINT put = 0;
    const FRESULT r = f_write(&f->f, buf, n, &put);
    return r == FR_OK ? (int32_t)put : fr(r);
}

static int s_file_seek(int h, uint32_t pos) {
    afile_t *f = fh(h);
    if (!f) return fr(FR_INVALID_OBJECT);
    if (pos > f_size(&f->f)) unmap(f);
    return fr(f_lseek(&f->f, pos));
}

static int32_t s_file_tell(int h) {
    afile_t *f = fh(h);
    return f ? (int32_t)f_tell(&f->f) : fr(FR_INVALID_OBJECT);
}

static int32_t s_file_size(int h) {
    afile_t *f = fh(h);
    return f ? (int32_t)f_size(&f->f) : fr(FR_INVALID_OBJECT);
}

static int s_file_sync(int h) {
    afile_t *f = fh(h);
    return f ? fr(f_sync(&f->f)) : fr(FR_INVALID_OBJECT);
}

static int s_file_truncate(int h) {
    afile_t *f = fh(h);
    if (!f) return fr(FR_INVALID_OBJECT);
    unmap(f);
    return fr(f_truncate(&f->f));
}

static int s_file_remove(const char *name) {
    char p[FSX_PATH];
    path_of(name, p);
    return fr(f_unlink(p));
}

static int s_file_rename(const char *from, const char *to) {
    char a[FSX_PATH], b[FSX_PATH];
    path_of(from, a);
    path_of(to, b);
    return fr(f_rename(a, b));
}

static int s_file_stat(const char *name, cmm2_stat *st) {
    char p[FSX_PATH];
    path_of(name, p);
    memset(st, 0, sizeof *st);
    if (fsx_is_root(p)) {
        if (!fsx_drive_ready(fsx_drive(p))) return fr(FR_NOT_READY);
        st->is_dir = 1;
        return 0;
    }
    FILINFO fi;
    const FRESULT r = f_stat(p, &fi);
    if (r != FR_OK) return fr(r);
    st->is_dir = (fi.fattrib & AM_DIR) != 0;
    st->size = st->is_dir ? 0 : (uint32_t)fi.fsize;
    st->year = (uint16_t)(1980 + (fi.fdate >> 9));
    st->month = (uint8_t)((fi.fdate >> 5) & 15), st->day = (uint8_t)(fi.fdate & 31);
    st->hour = (uint8_t)(fi.ftime >> 11), st->minute = (uint8_t)((fi.ftime >> 5) & 63);
    st->second = (uint8_t)((fi.ftime & 31) * 2);
    return 0;
}

static int s_dir_make(const char *name) {
    char p[FSX_PATH];
    path_of(name, p);
    return fr(f_mkdir(p));
}

static int s_dir_open(const char *path) {
    int h = 0;
    while (h < NDIRS && A.dir[h].used) h++;
    if (h == NDIRS) return fr(FR_TOO_MANY_OPEN_FILES);
    char p[FSX_PATH];
    path_of(path, p);
    const FRESULT r = f_opendir(&A.dir[h].d, p);
    if (r != FR_OK) return fr(r);
    A.dir[h].used = true;
    return h;
}

static int s_dir_read(int h, cmm2_dirent *e) {
    if (h < 0 || h >= NDIRS || !A.dir[h].used) return fr(FR_INVALID_OBJECT);
    FILINFO fi;
    const FRESULT r = f_readdir(&A.dir[h].d, &fi);
    if (r != FR_OK) return fr(r);
    if (!fi.fname[0]) return 0;
    snprintf(e->name, sizeof e->name, "%s", fi.fname);
    e->is_dir = (fi.fattrib & AM_DIR) != 0;
    e->size = e->is_dir ? 0 : (uint32_t)fi.fsize;
    return 1;
}

static int s_dir_close(int h) {
    if (h < 0 || h >= NDIRS || !A.dir[h].used) return fr(FR_INVALID_OBJECT);
    A.dir[h].used = false;
    return fr(f_closedir(&A.dir[h].d));
}

static int s_dir_change(const char *path) {
    char p[FSX_PATH];
    path_of(path, p);
    if (fsx_is_root(p) ? !fsx_drive_ready(fsx_drive(p)) : !fsx_is_dir(p)) return fr(FR_NO_PATH);
    strcpy(A.cwd, p);
    return 0;
}

/* "C:/GAMES" (the card) or "D:/x" (the stick), as MMBasic's CWD$ */
static int s_dir_current(char *buf, uint32_t size) {
    const int d = fsx_drive(A.cwd);
    const char *rest = A.cwd + (d ? 2 : 0);
    if (strlen(rest) + 3 > size) return -3;
    snprintf(buf, size, "%c:%s", fsx_letter(d), rest);
    const size_t n = strlen(buf);
    if (n > 3 && buf[n - 1] == '/') buf[n - 1] = 0;
    return 0;
}

/* ---- the display ---- */

static int s_video_mode(int mode, int depth, cmm2_video *v) {
    static const int bpp[6] = {0, 1, 4, 4, 16, 8};
    if (mode < 1 || mode > 5 || depth != bpp[mode] || !v) return -1;
    const int w = mode == 1 || mode == 3 ? 640 : 320, h = w == 640 ? 480 : 240;
    if (!vid_gfx_open(w, h, depth)) {
        set_err("no memory for the screen");
        return -4;
    }
    vid_gfx_layout(true, true);
    /* MMBasic's colours: MODE 1 white on black; MODE 2 and 3 RGB121; MODE 5 RGB332 */
    if (depth == 1) vid_gfx_palette(0, 0), vid_gfx_palette(1, 0xFFFFFF);
    else if (depth == 4)
        for (int i = 0; i < 16; i++)
            vid_gfx_palette(i, (i & 8 ? 0xFF0000u : 0) | ((uint32_t)((i >> 1) & 3) * 85u) << 8 | (i & 1 ? 0xFFu : 0));
    else if (depth == 8)
        for (int i = 0; i < 256; i++)
            vid_gfx_palette(i, (uint32_t)((i >> 5) * 255 / 7) << 16 | (uint32_t)(((i >> 2) & 7) * 255 / 7) << 8 |
                                   (uint32_t)((i & 3) * 255 / 3));
    const vid_gfx_t *g = vid_gfx();
    memset(g->fb, 0, (size_t)g->pitch * g->h);
    A.gfx = true;
    v->fb = g->fb;
    v->width = (uint32_t)g->w, v->height = (uint32_t)g->h;
    v->pitch = (uint32_t)g->pitch, v->bpp = (uint32_t)g->bpp;
    v->copies = 1;
    return 0;
}

static int s_video_palette(int start, int count, const uint8_t *rgb) {
    const vid_gfx_t *g = vid_gfx();
    if (!g || g->bpp == 16 || start < 0 || count < 0 || start + count > (1 << g->bpp)) return -1;
    for (int i = 0; i < count; i++, rgb += 3)
        vid_gfx_palette(start + i, (uint32_t)rgb[0] << 16 | (uint32_t)rgb[1] << 8 | rgb[2]);
    return 0;
}

static void s_video_wait(void) {
    const uint32_t f = vid_frame(), t0 = time_us_32();
    while (vid_frame() == f && time_us_32() - t0 < 50000u) tight_loop_contents();
    frank_watchdog_feed();
}

/* ---- keys held, pads, the mouse ---- */

/* the held keys from kbd's raw events: HID usages, modifiers as USB's bits */
static void keys_pump(void) {
    kbd_raw_t r;
    while (kbd_raw_get(&r)) {
        if (r.hid >= 0xE0 && r.hid <= 0xE7) {
            const uint8_t bit = (uint8_t)(1u << (r.hid - 0xE0));
            A.mods = r.down ? A.mods | bit : A.mods & ~bit;
            continue;
        }
        int i = 0;
        while (i < 6 && A.held[i] != r.hid) i++;
        if (i < 6) {                    /* up (or down again): out of the list */
            memmove(&A.held[i], &A.held[i + 1], (size_t)(5 - i));
            A.held[5] = 0;
        }
        if (r.down) {
            int n = 0;
            while (n < 6 && A.held[n]) n++;
            if (n == 6) memmove(&A.held[0], &A.held[1], 5), n = 5;
            A.held[n] = r.hid;
        }
    }
}

/* a HID usage as MMBasic's code for KEYDOWN: what it types on a US keyboard */
static int usage_code(uint8_t u, bool shift) {
    static const char num[] = "1!2@3#4$5%6^7&8*9(0)";
    static const char sym[] = "-_=+[{]}\\|??;:'\"`~,<.>/?";
    if (u >= 0x04 && u <= 0x1D) return (shift ? 'A' : 'a') + u - 0x04;
    if (u >= 0x1E && u <= 0x27) return num[(u - 0x1E) * 2 + shift];
    if (u >= 0x2D && u <= 0x38 && u != 0x32) return sym[(u - 0x2D) * 2 + shift];
    if (u >= 0x3A && u <= 0x45) return MM_F1 + u - 0x3A;
    if (u >= 0x59 && u <= 0x61) return '1' + u - 0x59;
    switch (u) {
        case 0x28: case 0x58: return '\r';
        case 0x29: return 0x1B;
        case 0x2A: return 0x08;
        case 0x2B: return 0x09;
        case 0x2C: return ' ';
        case 0x46: return MM_PRTSC;
        case 0x49: return MM_INSERT;
        case 0x4A: return MM_HOME;
        case 0x4B: return MM_PUP;
        case 0x4C: return MM_DEL;
        case 0x4D: return MM_END;
        case 0x4E: return MM_PDOWN;
        case 0x4F: return MM_RIGHT;
        case 0x50: return MM_LEFT;
        case 0x51: return MM_DOWN;
        case 0x52: return MM_UP;
        case 0x54: return '/';
        case 0x55: return '*';
        case 0x56: return '-';
        case 0x57: return '+';
        case 0x62: return '0';
        case 0x63: return '.';
        default: return 0;
    }
}

/* USB's modifier bits as KEYDOWN(7)'s: 1 Alt, 2 Ctrl, 4 GUI, 8 Shift, then the right hand's */
static int mm_mods(uint8_t m) {
    return (m & 1 ? 2 : 0) | (m & 2 ? 8 : 0) | (m & 4 ? 1 : 0) | (m & 8 ? 4 : 0) | (m & 16 ? 32 : 0) |
           (m & 32 ? 128 : 0) | (m & 64 ? 16 : 0) | (m & 128 ? 64 : 0);
}

static int s_keys_held(int keys[7]) {
    keys_pump();
    const bool shift = (A.mods & 0x22) != 0;
    int n = 0;
    for (int i = 5; i >= 0; i--)        /* the newest first, as KEYDOWN lists them */
        if (A.held[i]) {
            const int c = usage_code(A.held[i], shift);
            if (c) keys[n++] = c;
        }
    for (int i = n; i < 6; i++) keys[i] = 0;
    keys[6] = mm_mods(A.mods);
    return n;
}

static int s_keys_raw(uint8_t report[8]) {
    keys_pump();
    memset(report, 0, 8);
    report[0] = A.mods;
    int n = 0;
    for (int i = 0; i < 6; i++)
        if (A.held[i]) report[2 + n++] = A.held[i];
    return n;
}

/* frank_input's pad as DEVICE(GAMEPAD n, B)'s bits (a generic pad: no sticks) */
static int pad_bits(int n) {
    if (n < 1 || n > 2) return -1;
    const unsigned p = frank_input_pad(n - 1);
    static const struct { uint32_t fk, mm; } map[] = {
        {FRANK_PAD_UP, 128}, {FRANK_PAD_DOWN, 32}, {FRANK_PAD_LEFT, 256}, {FRANK_PAD_RIGHT, 64},
        {FRANK_PAD_SOUTH, 8192}, {FRANK_PAD_EAST, 2048}, {FRANK_PAD_WEST, 4096}, {FRANK_PAD_NORTH, 1024},
        {FRANK_PAD_L1, 16}, {FRANK_PAD_R1, 1}, {FRANK_PAD_L2, 16384}, {FRANK_PAD_R2, 512},
        {FRANK_PAD_START, 2}, {FRANK_PAD_SELECT, 8}, {FRANK_PAD_HOME, 4},
    };
    int b = 0;
    for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++)
        if (p & map[i].fk) b |= map[i].mm;
    return b;
}

static int s_gamepad(int n, int *lx, int *ly) {
    const int b = pad_bits(n);
    if (b >= 0 && lx) *lx = 128;
    if (b >= 0 && ly) *ly = 128;
    return b;
}

static int s_gamepad_axes(int n, int v[6]) {
    const int b = pad_bits(n);
    if (b >= 0) v[0] = v[1] = v[2] = v[3] = 128, v[4] = v[5] = 0;
    return b;
}

static void screen_size(int *w, int *h) {
    const vid_gfx_t *g = vid_gfx();
    *w = g ? g->w : 640, *h = g ? g->h : 480;
}

static int s_mouse(int m[4]) {
    int dx = 0, dy = 0, wh = 0;
    uint8_t b = 0;
    if (frank_input_mouse(&dx, &dy, &wh, &b)) A.mouse_seen = true;
    int w, h;
    screen_size(&w, &h);
    A.mx += dx, A.my += dy, A.mwheel += wh, A.mb = b;
    A.mx = A.mx < 0 ? 0 : A.mx >= w ? w - 1 : A.mx;
    A.my = A.my < 0 ? 0 : A.my >= h ? h - 1 : A.my;
    if (!A.mouse_seen) {
        memset(m, 0, 4 * sizeof *m);
        return 0;
    }
    m[0] = A.mx, m[1] = A.my;
    m[2] = (b & 1 ? 1 : 0) | (b & 2 ? 2 : 0) | (b & 4 ? 4 : 0);
    m[3] = A.mwheel;
    return 1;
}

static void s_mouse_set(int x, int y) {
    int w, h;
    screen_size(&w, &h);
    A.mx = x < 0 ? 0 : x >= w ? w - 1 : x;
    A.my = y < 0 ? 0 : y >= h ? h - 1 : y;
}

/* ---- sound ---- */

static int s_audio_start(void (*fill)(int16_t *buf, uint32_t frames)) { return audio_fill_start(fill); }
static void s_audio_stop(void) { audio_fill_stop(); }
static void s_audio_lock(void) { audio_fill_hold(true); }
static void s_audio_unlock(void) { audio_fill_hold(false); }

/* ---- I/O: the expansion header, by api/dev.c's fk_* ---- */

static struct {
    int (*gpio_mode)(int, int);
    void (*gpio_write)(int, int);
    int (*gpio_read)(int);
    int (*pwm_start)(int, unsigned, unsigned);
    void (*pwm_stop)(int);
    int (*i2c_open)(unsigned);
    int (*i2c_write)(int, const void *, unsigned, int);
    int (*i2c_read)(int, void *, unsigned, int);
    void (*i2c_close)(void);
    int (*spi_open)(unsigned, int);
    int (*spi_transfer)(const void *, void *, unsigned);
    void (*spi_close)(void);
} io;

static void io_bind(void) {
    if (io.gpio_mode) return;
    io.gpio_mode = exports_lookup("fk_gpio_mode");
    io.gpio_write = exports_lookup("fk_gpio_write");
    io.gpio_read = exports_lookup("fk_gpio_read");
    io.pwm_start = exports_lookup("fk_pwm_start");
    io.pwm_stop = exports_lookup("fk_pwm_stop");
    io.i2c_open = exports_lookup("fk_i2c_open");
    io.i2c_write = exports_lookup("fk_i2c_write");
    io.i2c_read = exports_lookup("fk_i2c_read");
    io.i2c_close = exports_lookup("fk_i2c_close");
    io.spi_open = exports_lookup("fk_spi_open");
    io.spi_transfer = exports_lookup("fk_spi_transfer");
    io.spi_close = exports_lookup("fk_spi_close");
}

static int io_err(const char *m) {
    set_err(m);
    return -1;
}

static int s_pin_setup(int gp, int mode, int pull) {
    io_bind();
    if (mode == CMM2_PIN_OFF) return io.gpio_mode(gp, 0) ? io_err("no such pin") : 0;
    if (mode == CMM2_PIN_ANALOG) return io_err("no analog inputs");
    if (mode == CMM2_PIN_OD) return io_err("no open-drain outputs");
    const int m = mode == CMM2_PIN_OUT ? 1 : pull == CMM2_PULL_UP ? 2 : pull == CMM2_PULL_DOWN ? 3 : 0;
    return io.gpio_mode(gp, m) ? io_err("not a free pin of the expansion header") : 0;
}
static int s_pin_read(int gp) {
    io_bind();
    const int v = io.gpio_read(gp);
    return v < 0 ? io_err("not set up") : v;
}
static void s_pin_write(int gp, int v) {
    io_bind();
    io.gpio_write(gp, v);
}
static int s_adc_read(int gp, uint32_t *uv) {
    (void)gp, (void)uv;
    return io_err("no analog inputs");
}
static int s_pwm_set(int gp, uint32_t freq, uint32_t duty) {
    io_bind();
    if (freq < 8 || freq > 1000000) return -3;
    return io.pwm_start(gp, freq, (unsigned)((uint64_t)duty * 1000u / 65535u)) ? io_err("not a free pin") : 0;
}
static int s_pwm_stop(int gp) {
    io_bind();
    io.pwm_stop(gp);
    return 0;
}
static int s_bus_pins(int kind, int bus, int a, int b, int c) {
    (void)kind, (void)bus, (void)a, (void)b, (void)c;
    return io_err("the header's buses have pins of their own");
}
static int s_i2c_open(int bus, int khz, int timeout_ms) {
    (void)timeout_ms;
    io_bind();
    if (bus != 0) return -1;
    return io.i2c_open((unsigned)khz * 1000u) ? io_err("I2C would not open") : 0;
}
static int s_i2c_close(int bus) {
    io_bind();
    if (bus != 0) return -1;
    io.i2c_close();
    return 0;
}
static int s_i2c_xfer(int bus, int addr, const uint8_t *w, uint32_t wn, uint8_t *r, uint32_t rn, int stop) {
    io_bind();
    if (bus != 0) return -1;
    if (wn && io.i2c_write(addr, w, wn, rn || !stop) < 0) return 1;
    if (rn && io.i2c_read(addr, r, rn, !stop) < 0) return 1;
    if (!wn && !rn) {
        uint8_t d;
        if (io.i2c_read(addr, &d, 1, !stop) < 0) return 1;
    }
    return 0;
}
static int s_spi_open(int bus, uint32_t hz, int mode) {
    io_bind();
    if (bus != 0) return -1;
    return io.spi_open(hz, mode) ? io_err("SPI would not open") : 0;
}
static int s_spi_close(int bus) {
    io_bind();
    if (bus != 0) return -1;
    io.spi_close();
    return 0;
}
static int s_spi_xfer(int bus, const uint8_t *tx, uint8_t *rx, uint32_t n) {
    io_bind();
    if (bus != 0) return -1;
    return io.spi_transfer(tx, rx, n) < 0 ? -3 : 0;
}
static int s_com_open(int com, uint32_t baud, int bits, int parity, int stop, uint32_t rxbuf) {
    (void)com, (void)baud, (void)bits, (void)parity, (void)stop, (void)rxbuf;
    return io_err("no COM ports");
}
static int s_com_close(int com) { (void)com; return -1; }
static int s_com_write(int com, const uint8_t *buf, uint32_t n) { (void)com, (void)buf, (void)n; return -1; }
static int s_com_read(int com, uint8_t *buf, uint32_t n) { (void)com, (void)buf, (void)n; return -1; }
static int s_com_avail(int com) { (void)com; return -1; }
static int s_com_connected(int com) { (void)com; return -1; }

/* ---- the network ---- */

enum { E_AGAIN = -11, E_NODEV = -19, E_MFILE = -24, E_NOTSUP = -95, E_NOTCONN = -107, E_TIMEDOUT = -110,
       E_REFUSED = -111, E_HOSTUNREACH = -113 };

static int s_net_poll(void) {
    net_poll();
    net_status_t s;
    net_cached(&s);
    return !s.ready ? 1 : s.wifi ? 2 : 1;
}

static int s_net_join(const char *ssid, const char *password) {
    return net_join(ssid, password ? password : "") ? E_HOSTUNREACH : 0;
}

static int s_net_leave(void) { return net_quit() ? E_NODEV : 0; }

static bool parse_ip(const char *s, uint8_t ip[4]) {
    unsigned a, b, c, d;
    if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return false;
    ip[0] = (uint8_t)a, ip[1] = (uint8_t)b, ip[2] = (uint8_t)c, ip[3] = (uint8_t)d;
    return true;
}

static int s_net_ifconfig(uint8_t a[16]) {
    net_status_t s;
    net_cached(&s);
    memset(a, 0, 16);
    if (!s.wifi || !parse_ip(s.ip, a)) return E_NOTCONN;
    a[4] = a[5] = a[6] = 255;           /* the module tells neither mask nor gateway: the usual */
    memcpy(&a[8], a, 3), a[11] = 1;
    memcpy(&a[12], &a[8], 4);
    return 0;
}

static int s_net_dns(const char *name, uint8_t ip[4]) {
    if (parse_ip(name, ip)) return 0;
    char t[16];
    if (net_resolve(name, t) || !parse_ip(t, ip)) return -2;
    return 0;
}

static asock_t *sk(int h) { return h >= 0 && h < NSOCKS && A.sock[h].used ? &A.sock[h] : NULL; }

static int s_sock_open(int type) {
    if (type != 1 && type != 2) return -22;
    for (int h = 0; h < NSOCKS; h++)
        if (!A.sock[h].used) {
            A.sock[h] = (asock_t){true, type, -1, 0, {0}, 0};
            return h;
        }
    return E_MFILE;
}

static int s_sock_bind(int h, int port) {
    asock_t *s = sk(h);
    if (!s) return -9;
    s->port = port;
    return 0;
}

static int sock_dial(asock_t *s, const uint8_t ip[4], int port) {
    char host[16];
    snprintf(host, sizeof host, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    const int id = net_open(s->type == 1 ? NET_TCP : NET_UDP, host, port);
    if (id < 0) {
        set_err(net_error());
        return E_REFUSED;
    }
    s->id = id;
    memcpy(s->peer, ip, 4), s->peer_port = port;
    return 0;
}

static int s_sock_connect(int h, const uint8_t ip[4], int port) {
    asock_t *s = sk(h);
    if (!s) return -9;
    if (s->id >= 0) net_close(s->id), s->id = -1;
    return sock_dial(s, ip, port);
}

static int s_sock_listen(int h, int backlog) {
    (void)h, (void)backlog;
    return E_NOTSUP;                    /* the module dials out only */
}

static int s_sock_accept(int h, uint8_t ip[4], int *port) {
    (void)h, (void)ip, (void)port;
    return E_NOTSUP;
}

static int s_sock_send(int h, const uint8_t *buf, int n, const uint8_t *ip, int port) {
    asock_t *s = sk(h);
    if (!s) return -9;
    if (s->type == 2 && ip && (s->id < 0 || memcmp(ip, s->peer, 4) || port != s->peer_port)) {
        if (s->id >= 0) net_close(s->id), s->id = -1;
        const int r = sock_dial(s, ip, port);
        if (r) return r;
    }
    if (s->id < 0) return E_NOTCONN;
    const int r = net_send(s->id, buf, n);
    return r < 0 ? E_NOTCONN : r;
}

static int s_sock_recv(int h, uint8_t *buf, int n, uint8_t *ip, int *port) {
    asock_t *s = sk(h);
    if (!s) return -9;
    if (s->id < 0) return E_NOTCONN;
    const int r = net_recv(s->id, buf, n);
    if (r == 0) return E_AGAIN;
    if (r < 0) return 0;                /* the peer closed, all taken */
    if (ip) memcpy(ip, s->peer, 4);
    if (port) *port = s->peer_port;
    return r;
}

static int s_sock_state(int h) {
    asock_t *s = sk(h);
    if (!s) return -9;
    if (s->id < 0) return 0;
    const int a = net_avail(s->id);
    return (a >= 0 ? 1 | 4 : 0) | (a > 0 ? 2 : 0) | (a < 0 ? 8 : 0);
}

static int s_sock_close(int h) {
    asock_t *s = sk(h);
    if (!s) return -9;
    if (s->id >= 0) net_close(s->id);
    s->used = false;
    return 0;
}

/* ---- the table ---- */

/* the firmware's doubles (the Pico SDK's, by their linker names) */
#define DBL_DECL(n) extern char dbl_##n __asm__(#n);
PMDOUBLE_LIST(DBL_DECL)
#undef DBL_DECL
#define DBL_REF(n) &dbl_##n,
static const void *const doubles[] = {PMDOUBLE_LIST(DBL_REF)};
#undef DBL_REF

static const struct cmm2_services svc = {
    .version = API_VERSION,
    .size = sizeof(struct cmm2_services),
    .con_putc = s_con_putc, .con_puts = s_con_puts, .con_getc = s_con_getc, .con_screen = s_con_screen,
    .micros = s_micros, .delay_us = s_delay_us, .datetime = s_datetime,
    .poll = s_poll, .leave = s_leave, .cpu_hz = s_cpu_hz, .break_take = s_break_take,
    .alloc = s_alloc, .release = s_release,
    .mem_copy = s_mem_copy, .mem_fill = s_mem_fill, .mem_move = s_mem_move, .io_error = s_io_error,
    .psram_size = s_psram_size,
    .file_open = s_file_open, .file_close = s_file_close, .file_read = s_file_read, .file_write = s_file_write,
    .file_seek = s_file_seek, .file_tell = s_file_tell, .file_size = s_file_size, .file_sync = s_file_sync,
    .file_truncate = s_file_truncate, .file_remove = s_file_remove, .file_rename = s_file_rename,
    .file_stat = s_file_stat, .dir_make = s_dir_make, .dir_open = s_dir_open, .dir_read = s_dir_read,
    .dir_close = s_dir_close, .dir_change = s_dir_change, .dir_current = s_dir_current,
    .video_mode = s_video_mode, .video_palette = s_video_palette, .video_wait = s_video_wait,
    .keys_held = s_keys_held, .keys_raw = s_keys_raw, .gamepad = s_gamepad,
    .audio_start = s_audio_start, .audio_stop = s_audio_stop, .audio_lock = s_audio_lock,
    .audio_unlock = s_audio_unlock,
    .mouse = s_mouse, .mouse_set = s_mouse_set, .gamepad_axes = s_gamepad_axes,
    .pin_setup = s_pin_setup, .pin_read = s_pin_read, .pin_write = s_pin_write, .adc_read = s_adc_read,
    .pwm_set = s_pwm_set, .pwm_stop = s_pwm_stop, .bus_pins = s_bus_pins,
    .i2c_open = s_i2c_open, .i2c_close = s_i2c_close, .i2c_xfer = s_i2c_xfer,
    .spi_open = s_spi_open, .spi_close = s_spi_close, .spi_xfer = s_spi_xfer,
    .com_open = s_com_open, .com_close = s_com_close, .com_write = s_com_write, .com_read = s_com_read,
    .com_avail = s_com_avail, .com_connected = s_com_connected,
    .doubles = doubles,
    .datetime_set = s_datetime_set, .watchdog = s_watchdog,
    .net_poll = s_net_poll, .net_join = s_net_join, .net_leave = s_net_leave, .net_ifconfig = s_net_ifconfig,
    .net_dns = s_net_dns, .sock_open = s_sock_open, .sock_bind = s_sock_bind, .sock_connect = s_sock_connect,
    .sock_listen = s_sock_listen, .sock_accept = s_sock_accept, .sock_send = s_sock_send,
    .sock_recv = s_sock_recv, .sock_state = s_sock_state, .sock_close = s_sock_close,
};

/* ---- loading ---- */

static uint32_t crc_table[256];
static uint32_t crc32_update(uint32_t c, const uint8_t *p, uint32_t n) {
    if (!crc_table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            crc_table[i] = v;
        }
    c = ~c;
    while (n--) c = crc_table[(c ^ *p++) & 0xFF] ^ (c >> 8);
    return ~c;
}

bool app_is_app(const char *path) {
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return false;
    char m[8] = {0};
    UINT got = 0;
    f_read(&f, m, sizeof m, &got);
    f_close(&f);
    return got == 8 && !memcmp(m, PMIMG_MAGIC, 8);
}

/* everything the run took, however it ended (prog_at_end) */
static void app_end(void) {
    log_flush();
    for (int i = 0; i < NFILES; i++)
        if (A.file[i].used) file_drop(&A.file[i]);
    for (int i = 0; i < NDIRS; i++)
        if (A.dir[i].used) f_closedir(&A.dir[i].d), A.dir[i].used = false;
    for (int i = 0; i < NSOCKS; i++)
        if (A.sock[i].used) s_sock_close(i);
    for (int i = 0; i < NBLOCKS; i++)
        if (A.block[i]) free(A.block[i]), A.block[i] = NULL;
    audio_fill_stop();
    if (A.sram) free(A.sram), A.sram = NULL;
    if (A.stack) {
        uint32_t i = 0;
        while (i < A.stack_size && A.stack[i] == 0xA5) i++;
        printf("app: its stack: %lu of %lu KB used\n", (unsigned long)((A.stack_size - i) / 1024),
               (unsigned long)(A.stack_size / 1024));
        free(A.stack), A.stack = NULL;
    }
    if (A.area) free(A.area), A.area = NULL;
    A.wd_ms = 0;
}

static int refuse(const char *path, const char *why) {
    term_printf("%s: %s\n", fsx_name(path), why);
    printf("app: %s: %s\n", path, why);
    return -1;
}

/* reads n bytes at the file's position into dst (SRAM or PSRAM) through an
 * SRAM chunk, the CRC kept */
static bool read_to(FIL *f, uint8_t *dst, uint32_t n, uint8_t *chunk, uint32_t *crc) {
    while (n) {
        const UINT k = n < CHUNK ? n : CHUNK;
        UINT got = 0;
        if (f_read(f, chunk, k, &got) != FR_OK || got != k) return false;
        *crc = crc32_update(*crc, chunk, k);
        memcpy(dst, chunk, k);
        dst += k, n -= k;
        frank_watchdog_feed();
    }
    return true;
}

/* fn(start) in thread mode on the process stack, as the PicoMite runs a program: PSP at `top`, PSPLIM `limit`;
 * interrupts stay on the main stack. The programs count on it: radio.app's decoders move the stack pointer to a
 * stack of their own and set PSPLIM for it (apps/codecbench/arena.c). Back on the main stack after. */
static int __attribute__((naked, noinline)) call_on_psp(int (*fn)(cmm2img_start *), cmm2img_start *s, void *top,
                                                        void *limit) {
    __asm volatile(
        "push {r4, r5, r6, lr}\n"
        "mrs r4, control\n"
        "movs r5, #0\n"
        "msr psplim, r5\n"
        "msr psp, r2\n"
        "msr psplim, r3\n"
        "orr r5, r4, #2\n"             /* SPSEL: the process stack */
        "msr control, r5\n"
        "isb\n"
        "mov r5, r0\n"
        "mov r0, r1\n"
        "blx r5\n"
        "msr control, r4\n"            /* the main stack again, where the pushes are */
        "isb\n"
        "movs r5, #0\n"
        "msr psplim, r5\n"
        "pop {r4, r5, r6, pc}\n");
}

static int app_main(int argc, char **argv) {
    const char *path = argv[0];
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return refuse(path, "cannot be opened");
    pmimg_header h;
    pmimg_sram sr = {0};
    UINT got = 0;
    if (f_read(&f, &h, sizeof h, &got) != FR_OK || got != sizeof h || memcmp(h.magic, PMIMG_MAGIC, 8)) {
        f_close(&f);
        return refuse(path, "not a PicoMite program (.app)");
    }
    const char *why = NULL;
    if (h.hdr_version != PMIMG_HDR_VERSION && h.hdr_version != PMIMG_HDR_SRAM) why = "a newer header than this loader's";
    else if (h.kind != PMIMG_KIND_APP) why = "a USER module, not a program";
    else if (h.target != PMIMG_TARGET) why = "not built for the RP2350";
    else if (h.api_version > API_VERSION) why = "needs newer services than these";
    else if (h.align_log2 > 16) why = "an alignment beyond 64 KB";
    if (!why && h.hdr_version == PMIMG_HDR_SRAM &&
        (f_read(&f, &sr, sizeof sr, &got) != FR_OK || got != sizeof sr || sr.offset + sr.size > h.image_size ||
         sr.align_log2 > 12))
        why = "its SRAM part is damaged";
    if (why) {
        f_close(&f);
        return refuse(path, why);
    }
    const uint32_t align = (h.flags & PMIMG_FLAG_MOVT) ? 0x10000u : h.align_log2 > 3 ? 1u << h.align_log2 : 8u;
    const uint32_t stack = (h.stack_size ? (h.stack_size + 7) & ~7u : PMIMG_STACK) + STACK_MARGIN;
    const uint32_t need = h.image_size + h.bss_size + h.heap_min + align + 16;

    /* the block: as much PSRAM as there is, but what the firmware keeps */
    const size_t freeb = frank_psram_free();
    uint32_t size = freeb > PSRAM_KEEP ? (uint32_t)(freeb - PSRAM_KEEP) : 0;
    while (size >= need && !(A.area = frank_psram_malloc(size))) size -= 64u * 1024u;
    if (!A.area) {
        f_close(&f);
        char m[96];
        snprintf(m, sizeof m, "needs %lu KB of PSRAM, %lu KB free", (unsigned long)(need / 1024),
                 (unsigned long)(freeb / 1024));
        return refuse(path, m);
    }
    A.area_size = size;
    A.base = (uint8_t *)(((uintptr_t)A.area + align - 1) & ~(uintptr_t)(align - 1));

    /* the image and its relocations, the CRC over both */
    uint8_t *chunk = frank_sram_malloc(CHUNK);
    if (!chunk) {
        f_close(&f);
        return refuse(path, "no SRAM to read it through");
    }
    uint32_t crc = 0;
    bool ok = read_to(&f, A.base, h.image_size, chunk, &crc);
    const int32_t diff = (int32_t)((uintptr_t)A.base - h.link_base);
    if (h.hdr_version == PMIMG_HDR_SRAM && sr.size + sr.bss) {
        const uint32_t sa = 1u << sr.align_log2, sn = sr.size + sr.bss + sa;
        uint8_t *blk = frank_sram_malloc(sn);
        if (!blk) {
            free(chunk);
            f_close(&f);
            char m[80];
            snprintf(m, sizeof m, "needs %lu KB of SRAM in one block for its SRAM part", (unsigned long)(sn / 1024));
            return refuse(path, m);
        }
        A.sram = blk;
    }
    uint8_t *sram_at = A.sram ? (uint8_t *)(((uintptr_t)A.sram + (1u << sr.align_log2) - 1) &
                                            ~(uintptr_t)((1u << sr.align_log2) - 1))
                              : NULL;
    const int32_t sdiff = sram_at ? (int32_t)((uintptr_t)sram_at - sr.link) : 0;
    uint32_t left = h.reloc_count;
    while (ok && left) {
        const uint32_t k = left < CHUNK / 4 ? left : CHUNK / 4;
        if (f_read(&f, chunk, k * 4, &got) != FR_OK || got != k * 4) {
            ok = false;
            break;
        }
        crc = crc32_update(crc, chunk, k * 4);
        const uint32_t *r = (const uint32_t *)chunk;
        for (uint32_t i = 0; i < k && ok; i++) {
            const uint32_t off = PMIMG_REL_OFFSET(r[i]);
            if (off + 4 > h.image_size) {
                ok = false;
                break;
            }
            uint8_t *at = A.base + off;
            if (PMIMG_REL_KIND(r[i]) == PMIMG_REL_ABS32) {
                uint32_t v;
                memcpy(&v, at, 4);
                /* an address of the SRAM part, its end included (a stack's top there) */
                if (sram_at && v - sr.link <= sr.size + sr.bss) v += (uint32_t)sdiff;
                else v += (uint32_t)diff;
                memcpy(at, &v, 4);
            } else if (PMIMG_REL_KIND(r[i]) == PMIMG_REL_MOVT) {
                /* a Thumb-2 MOVT: imm16 = imm4:i:imm3:imm8, in two halfwords */
                uint16_t hw[2];
                memcpy(hw, at, 4);
                uint32_t imm = (uint32_t)(hw[0] & 15) << 12 | (uint32_t)((hw[0] >> 10) & 1) << 11 |
                               (uint32_t)((hw[1] >> 12) & 7) << 8 | (hw[1] & 255);
                imm = (imm + ((uint32_t)diff >> 16)) & 0xFFFF;
                hw[0] = (uint16_t)((hw[0] & ~0x040Fu) | (imm >> 12) | ((imm >> 11) & 1) << 10);
                hw[1] = (uint16_t)((hw[1] & ~0x70FFu) | ((imm >> 8) & 7) << 12 | (imm & 255));
                memcpy(at, hw, 4);
            } else ok = false;
        }
        left -= k;
    }
    free(chunk);
    f_close(&f);
    if (!ok) return refuse(path, "the file is cut short or damaged");
    if (crc != h.crc32) return refuse(path, "its CRC is wrong: the file is damaged");
    memset(A.base + h.image_size, 0, h.bss_size);
    if (sram_at) {
        memcpy(sram_at, A.base + sr.offset, sr.size);
        memset(sram_at + sr.size, 0, sr.bss);
    }
    uint8_t *heap = (uint8_t *)(((uintptr_t)A.base + h.image_size + h.bss_size + 7) & ~(uintptr_t)7);
    const uint32_t heap_size = (uint32_t)((A.area + A.area_size) - heap) & ~7u;
    if (heap_size < h.heap_min) return refuse(path, "not enough memory for its heap");

    /* its stack: below this one on the compiler's stack when that has room (8 KB left above it for the
     * interrupts); else a block of the SRAM, or the PSRAM */
    uint32_t sp, mlim;
    __asm volatile("mov %0, sp\nmrs %1, msplim" : "=r"(sp), "=r"(mlim));
    uint8_t *stack_top = (uint8_t *)((sp - 8192u) & ~7u), *stack_limit = (uint8_t *)mlim + 64;
    if (stack_top < stack_limit || (uint32_t)(stack_top - stack_limit) < stack) {
        A.stack = frank_sram_malloc(stack + 8);
        if (!A.stack) A.stack = frank_psram_malloc(stack + 8);
        if (!A.stack) return refuse(path, "no memory for its stack");
        A.stack_size = stack;
        memset(A.stack, 0xA5, stack);   /* (app_end tells how deep it went) */
        stack_top = (uint8_t *)(((uintptr_t)A.stack + stack) & ~(uintptr_t)7);
        stack_limit = A.stack + 64;
    }

    A.start = (cmm2img_start){&svc, argc, A.argv, heap, heap_size, (uint32_t)(uintptr_t)A.base, NULL, 0, NULL};
    guard_add_code(A.base, h.image_size);
    if (sram_at) guard_add_code(sram_at, sr.size);
    printf("app: %s at %08lx, %lu KB, heap %lu KB, stack %lu KB%s\n", fsx_name(path), (unsigned long)(uintptr_t)A.base,
           (unsigned long)(h.image_size / 1024), (unsigned long)(heap_size / 1024), (unsigned long)(stack / 1024),
           sram_at ? ", an SRAM part" : "");
    int (*entry)(cmm2img_start *) = (int (*)(cmm2img_start *))(uintptr_t)(A.base + h.entry);
    if (!setjmp(A.leave)) A.code = call_on_psp(entry, &A.start, stack_top, stack_limit);
    return A.code;
}

int app_run(const char *cwd, int argc, char **argv) {
    memset(&A, 0, sizeof A);
    A.screen = true;
    strncpy(A.cwd, cwd, FSX_PATH - 1);
    /* argv[0] its name as RUN gave it, then its words */
    int n = 0;
    for (; n < argc && n < 23; n++) A.argv[n] = argv[n];
    A.argv[n] = NULL;
    kbd_flush();
    prog_at_end(app_end);
    prog_soft_break(true);
    return cc_run_native(cwd, app_main, n, A.argv);
}

#endif
