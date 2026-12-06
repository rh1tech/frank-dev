/*
 * Prince of Persia (SDLPoP, as frank-prince runs it on the FRANK boards) as a
 * frank-dev program: frank-prince's board (its HDMI frame and palette, its
 * PSRAM allocator, the SD card, the PS/2 keyboard, the I2S audio) on <fk.h>.
 * SDLPoP and frank-prince's SDL subset (port/SDL_port.c) are as they were.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <fk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "HDMI.h"
#include "audio/audio_i2s_driver.h"
#include "pop_fs.h"
#include "ps2kbd/ps2kbd_wrapper.h"
#include "psram_allocator.h"

int errno;
extern int sdlpop_entry(int argc, char *argv[]);

/* ---- time ---- */

static void pump(void);

void sleep_ms(uint32_t ms) {
    const unsigned long long end = fk_time_us() + (unsigned long long)ms * 1000;
    do pump();
    while (fk_time_us() < end);
}

void sleep_us(uint64_t us) {
    const unsigned long long end = fk_time_us() + us;
    while (fk_time_us() < end) fk_yield();
}

/* ---- the screen: 320x240 at 8 bits, its palette faded as frank-prince's HDMI did ---- */

static uint8_t *fb;
static uint32_t pal[256];
static uint8_t fade, fade_rows;
static int loading;

/* gamma-corrected brightness for fade levels 0..47 (frank-prince's HDMI.c) */
static const uint8_t fade_gamma[48] = {
    255, 253, 251, 249, 247, 245, 243, 241, 239, 236, 234, 231, 229, 226, 223, 220,
    217, 214, 211, 208, 204, 201, 197, 193, 189, 185, 181, 176, 172, 167, 162, 156,
    151, 145, 139, 133, 126, 119, 112, 104, 96, 88, 79, 69, 59, 48, 36, 23};

static void show_colour(int i) {
    uint32_t c = pal[i];
    const int row = i / 16;
    if (fade && (fade >= 48 || fade_rows == 0 || (fade_rows & (1 << row)))) {
        if (fade >= 48) c = 0;
        else {
            const unsigned s = fade_gamma[fade];
            c = (((c >> 16) & 255) * s >> 8) << 16 | (((c >> 8) & 255) * s >> 8) << 8 | ((c & 255) * s >> 8);
        }
    }
    fk_gfx_palette(i, c);
}

static void screen_open(void) {
    if (fb) return;
    fb = fk_gfx_open(320, 240, 8);
    if (!fb) {
        printf("prince: no 320x240 screen\n");
        exit(1);
    }
}

void graphics_set_buffer(uint8_t *buffer) { (void)buffer; }
uint8_t *graphics_get_buffer(void) { screen_open(); return fb; }
uint32_t graphics_get_width(void) { return 320; }
uint32_t graphics_get_height(void) { return 240; }
void graphics_set_palette(uint8_t i, uint32_t rgb) {
    pal[i] = rgb & 0xFFFFFF;
    show_colour(i);
}
void graphics_restore_sync_colors(void) {}
void graphics_set_fade_level(uint8_t level, uint16_t rows) {
    fade = level, fade_rows = (uint8_t)rows;
    for (int i = 0; i < 256; i++) show_colour(i);
}
uint8_t graphics_get_fade_level(void) { return fade; }
void graphics_set_loading_mode(bool on) { loading = on; }
bool graphics_get_loading_mode(void) { return loading; }
void graphics_set_bgcolor(uint32_t rgb) { (void)rgb; }
uint32_t graphics_get_hdmi_irq_count(void) { return fk_frame_count(); }
uint32_t graphics_get_hdmi_underrun_count(void) { return 0; }
uint32_t graphics_get_buffer_swap_count(void) { return fk_frame_count(); }

/* ---- frank-prince's PSRAM allocator (drivers/psram_allocator.c), on one block
 * of the program's heap: a bump allocator, scratch buffers at its start, a
 * temporary area for the music at its end ---- */

#define ARENA (6 * 1024 * 1024)
#define SCRATCH_SIZE (512 * 1024)
#define TEMP_SIZE (512 * 1024)
#define PERM_SIZE (ARENA - TEMP_SIZE)
static uint8_t *arena;
static size_t perm_off = SCRATCH_SIZE, temp_off, session_mark;
static int temp_mode, sram_mode;

static int in_arena(const void *p) { return arena && (const uint8_t *)p >= arena && (const uint8_t *)p < arena + ARENA; }

void *psram_malloc(size_t size) {
    if (sram_mode) return malloc(size);
    size = (size + 3) & ~(size_t)3;
    const size_t total = size + sizeof(size_t);
    size_t *h;
    if (temp_mode) {
        if (temp_off + total > TEMP_SIZE) return NULL;
        h = (size_t *)(arena + PERM_SIZE + temp_off);
        temp_off += total;
    } else {
        if (perm_off + total > PERM_SIZE) {
            printf("prince: out of memory (%u wanted)\n", (unsigned)size);
            return NULL;
        }
        h = (size_t *)(arena + perm_off);
        perm_off += total;
    }
    *h = size;
    return h + 1;
}

void *psram_realloc(void *p, size_t n) {
    if (!p) return psram_malloc(n);
    if (!n) return psram_free(p), NULL;
    if (!in_arena(p)) return realloc(p, n);
    const size_t old = ((size_t *)p)[-1];
    if (n <= old) return p;
    void *q = psram_malloc(n);
    if (q) memcpy(q, p, old);
    return q;
}

void psram_free(void *p) {
    if (p && !in_arena(p)) free(p);          /* in the arena: nothing (a bump allocator) */
}
void psram_reset(void) { perm_off = SCRATCH_SIZE, temp_off = 0, session_mark = 0; }
void psram_mark_session(void) { session_mark = perm_off; }
void psram_restore_session(void) {
    if (session_mark) perm_off = session_mark, temp_off = 0;
}
void *psram_get_scratch_1(size_t n) { return n > 128 * 1024 ? NULL : arena; }
void *psram_get_scratch_2(size_t n) { return n > 128 * 1024 ? NULL : arena + 128 * 1024; }
void *psram_get_file_buffer(size_t n) { return n > 256 * 1024 ? NULL : arena + 256 * 1024; }
void psram_set_temp_mode(int on) { temp_mode = on; }
void psram_reset_temp(void) { temp_off = 0; }
size_t psram_get_temp_offset(void) { return temp_off; }
void psram_set_temp_offset(size_t o) { temp_off = o; }
void psram_set_sram_mode(int on) { sram_mode = on; }

/* ---- the card: frank-prince's paths ("prince/KID.DAT") from the root ---- */

bool pop_fs_init(void) { return true; }
void pop_fs_reset(void) {}
const char *pop_fs_make_path(char *dst, size_t cap, const char *path) {
    if (!dst || !cap) return "";
    if (!path) path = "";
    while (path[0] == '.' && path[1] == '/') path += 2;
    if (path[0] == '0' && path[1] == ':') path += 2;
    snprintf(dst, cap, "%s%s", path[0] == '/' ? "" : "/", path);
    for (char *p = dst; *p; p++)
        if (*p == '\\') *p = '/';
    return dst;
}
FIL *pop_fs_open(const char *path, const char *mode) {
    char full[256];
    pop_fs_make_path(full, sizeof full, path);
    char m[4] = "rb";
    if (mode && strchr(mode, 'w')) strcpy(m, "wb");
    else if (mode && strchr(mode, 'a')) strcpy(m, "ab");
    return fopen(full, m);
}
size_t pop_fs_read(void *p, size_t s, size_t n, FIL *f) { return f ? fread(p, s, n, f) : 0; }
size_t pop_fs_write(const void *p, size_t s, size_t n, FIL *f) { return f ? fwrite(p, s, n, f) : 0; }
int pop_fs_seek(FIL *f, long o, int w) { return f ? fseek(f, o, w) : -1; }
long pop_fs_tell(FIL *f) { return f ? ftell(f) : -1; }
int pop_fs_close(FIL *f) { return f ? fclose(f) : 0; }
bool pop_fs_exists(const char *path) {
    FIL *f = pop_fs_open(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}
bool pop_fs_mkdir(const char *path) {
    char full[256];
    return mkdir(pop_fs_make_path(full, sizeof full, path), 0) == 0;
}
bool pop_fs_delete(const char *path) {
    char full[256];
    return remove(pop_fs_make_path(full, sizeof full, path)) == 0;
}
FSIZE_t f_size(FIL *f) {
    const long here = ftell(f);
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, here, SEEK_SET);
    return (FSIZE_t)n;
}

/* fscanf, which frank-dev's C library lacks: what SDLPoP asks of it (its INI
 * reader, the music's names.txt): white space, literals, %d %i %u %x %s %c
 * %[set] and %n, with widths and *, read through fgetc/ungetc */
#include <ctype.h>
#include <stdarg.h>

int fscanf(FILE *f, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int got = 0, any = 0, n = 0, c = 0;
#define GET() (c = fgetc(f), c != EOF ? n++ : 0, c)
#define UNGET() (c != EOF ? (ungetc(c, f), n--) : 0)
    for (const char *p = fmt; *p; p++) {
        if (isspace((unsigned char)*p)) {                   /* any white space, none too */
            while (GET() != EOF && isspace(c)) {}
            UNGET();
            continue;
        }
        if (*p != '%' || p[1] == '%') {                     /* a literal */
            if (*p == '%') p++;
            if (GET() != *p) {
                UNGET();
                break;
            }
            continue;
        }
        p++;
        const int skip = *p == '*';
        if (skip) p++;
        int width = 0;
        while (isdigit((unsigned char)*p)) width = width * 10 + (*p++ - '0');
        if (*p == 'n') {
            if (!skip) *va_arg(ap, int *) = n;
            continue;
        }
        if (*p == 'd' || *p == 'i' || *p == 'u' || *p == 'x') {
            const int base = *p == 'x' ? 16 : 10;
            while (GET() != EOF && isspace(c)) {}
            char num[24];
            int k = 0;
            if (c == '-' || c == '+') num[k++] = (char)c, GET();
            while (c != EOF && k < 23 && (width == 0 || k < width) &&
                   (base == 16 ? isxdigit(c) : isdigit(c)))
                num[k++] = (char)c, GET();
            UNGET();
            num[k] = 0;
            if (!k || (k == 1 && (num[0] == '-' || num[0] == '+'))) break;
            any = 1;
            if (!skip) *va_arg(ap, int *) = (int)strtol(num, NULL, base), got++;
            continue;
        }
        if (*p == 's' || *p == 'c' || *p == '[') {
            unsigned char set[256];
            memset(set, 0, sizeof set);
            int invert = 0;
            if (*p == '[') {                                /* the scanset */
                p++;
                if (*p == '^') invert = 1, p++;
                if (*p == ']') set[']'] = 1, p++;
                for (; *p && *p != ']'; p++) set[(unsigned char)*p] = 1;
            } else if (*p == 's') {
                while (GET() != EOF && isspace(c)) {}
                UNGET();
            }
            char *out = skip ? NULL : va_arg(ap, char *);
            int k = 0;
            const int max = width ? width : (*p == 'c' ? 1 : 1 << 30);
            while (k < max && GET() != EOF) {
                int ok = *p == 'c' ? 1 : *p == 's' ? !isspace(c) : (set[c] != invert);
                if (!ok) {
                    UNGET();
                    break;
                }
                if (out) out[k] = (char)c;
                k++;
            }
            if (!k) break;
            any = 1;
            if (out) {
                if (*p != 'c') out[k] = 0;
                got++;
            }
            continue;
        }
        break;                                              /* not one it knows */
    }
#undef GET
#undef UNGET
    va_end(ap);
    return (!got && !any && feof(f)) ? EOF : got;
}

/* ---- the keyboard: SDL scancodes are HID usages, as fk_key_event's ---- */

static uint8_t held[256];
static struct { uint8_t hid, down, mods; } evq[64];
static unsigned evh, evt;
static int quit_asked;

static void keys(void) {
    fk_keyev_t e;
    while (fk_key_event(&e)) {
        held[e.hid] = e.down;
        if (evh - evt < 64) evq[evh % 64].hid = e.hid, evq[evh % 64].down = e.down, evq[evh % 64].mods = e.mods, evh++;
    }
    fk_key_t k;
    while (fk_key_get(&k)) {}                   /* the typed keys are not the game's */
}

void ps2kbd_init(void) {}
void ps2kbd_tick(void) { keys(); }
int ps2kbd_events_pending(void) { return evh != evt; }
int ps2kbd_is_key_pressed(int sc) { return sc >= 0 && sc < 256 && held[sc]; }
int ps2kbd_get_key(int *pressed, int *scancode, int *modifier) {
    if (evh == evt) return 0;
    const int i = evt++ % 64;
    *pressed = evq[i].down, *scancode = evq[i].hid;
    /* SDL's KMOD_LSHIFT, KMOD_LCTRL, KMOD_LALT */
    *modifier = (evq[i].mods & FK_MOD_SHIFT ? 0x0001 : 0) | (evq[i].mods & FK_MOD_CTRL ? 0x0040 : 0) |
                (evq[i].mods & FK_MOD_ALT ? 0x0100 : 0);
    return 1;
}

/* ---- sound: the game's SDL callback, called for as much as fits ---- */

static audio_callback_fn audio_cb;
static void *audio_ud;
static int audio_ch, audio_on;
static volatile int audio_locked;

bool audio_i2s_driver_init(uint32_t rate, uint8_t channels, audio_callback_fn cb, void *ud) {
    if (fk_audio_open(rate)) return false;
    audio_cb = cb, audio_ud = ud, audio_ch = channels ? channels : 2, audio_on = 0;
    return true;
}
void audio_i2s_driver_set_enabled(bool on) { audio_on = on; }
bool audio_i2s_driver_is_enabled(void) { return audio_on; }
void audio_i2s_driver_shutdown(void) { audio_on = 0, audio_cb = NULL, fk_audio_close(); }
uint8_t audio_i2s_driver_get_silence(void) { return 0; }
void audio_i2s_driver_lock(void) { audio_locked = 1; }
void audio_i2s_driver_unlock(void) { audio_locked = 0; }
void audio_i2s_driver_pump(void) {
    if (!audio_cb || !audio_on || audio_locked) return;
    static short buf[2 * 512];
    for (int guard = 0; guard < 4; guard++) {
        const unsigned room = fk_audio_free();
        if (room < 256) break;
        const unsigned n = room > 512 ? 512 : room;
        audio_cb(audio_ud, (uint8_t *)buf, (int)(n * (unsigned)audio_ch * 2));
        if (audio_ch == 1)                       /* mono: each sample to both sides */
            for (int i = (int)n - 1; i >= 0; i--) buf[2 * i + 1] = buf[2 * i] = buf[i];
        fk_audio_write(buf, n);
    }
}

static void pump(void) {
    audio_i2s_driver_pump();
    keys();
}

/* ---- the start ---- */

int main(int argc, char **argv) {
    arena = malloc(ARENA);
    if (!arena) {
        printf("prince: needs %d MB of memory\n", ARENA >> 20);
        return 1;
    }
    struct stat st;
    if (stat("/prince/KID", &st) || !S_ISDIR(st.st_mode)) {
        printf("prince: the game's files go in /prince on the card (frank-prince's sdcard/prince.zip)\n");
        return 1;
    }
    screen_open();
    (void)quit_asked;
    char *args[] = {"prince", NULL};
    const int r = sdlpop_entry(argc > 1 ? argc : 1, argc > 1 ? argv : args);
    fk_gfx_close();
    return r;
}

/* ---- what SDLPoP asks of POSIX ---- */

int fstat(int fd, struct stat *st) {
    FILE *f = (FILE *)fd;
    if (!f) return -1;
    st->st_size = (long)f_size(f), st->st_mode = 0100000;
    return 0;
}

