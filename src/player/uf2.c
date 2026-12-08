/*
 * frank-dev — a program as a firmware (uf2.h): a player from frank-dev's own
 * flash (deflated there: player_blob.S, inflate.c), the program after it, as
 * UF2 blocks. A C program is the object TinyCC links; a Lua one is the script
 * with the modules it requires (player.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The blocks are the Pico SDK's (picotool's): first one block for the
 * RP2350-E10 erratum (family "absolute", at 0x10FFFF00, which the boot ROM's
 * drive takes and drops), then the image for family "RP2350 ARM secure",
 * 256 bytes per block, with no holes: the bytes between the player and the
 * program's header are 0xFF, as an erased flash has them. tools/mkuf2.py
 * writes the same on a PC.
 */
#include "uf2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cc.h"
#include "ff.h"
#include "frank/platform.h"
#ifndef FRANK_HOST
#include "pico.h"   /* the board: FRANK_BOARD_ID, its clocks */
#endif
#ifndef FRANK_BOARD_ID   /* the desktop build */
#define FRANK_BOARD_ID "PC"
#define FRANK_BOARD_NAME "the desktop build"
#endif
#ifndef FRANK_CPU_MHZ
#define FRANK_CPU_MHZ 504
#endif
#ifndef FRANK_PSRAM_MHZ
#define FRANK_PSRAM_MHZ 133
#endif
#ifndef FRANK_FLASH_MHZ
#define FRANK_FLASH_MHZ 66
#endif
#include "fs/fsx.h"
#include "player/inflate.h"
#include "player/player.h"
#include "sys/sys.h"

#define UF2_MAGIC0 0x0A324655u
#define UF2_MAGIC1 0x9E5D5157u
#define UF2_MAGIC_END 0x0AB16F30u
#define UF2_FLAG_FAMILY 0x00002000u
#define UF2_FLAG_EXT 0x00008000u
#define FAMILY_ABSOLUTE 0xE48BFF57u
#define FAMILY_RP2350_ARM_S 0xE48BFF59u
#define FLASH_BASE 0x10000000u
#define TMP_PROGRAM "/tmp/uf2.bin"

typedef struct {
    uint32_t magic0, magic1, flags, addr, size, blockno, nblocks, family;
    uint8_t data[476];
    uint32_t magic_end;
} uf2_block_t;
_Static_assert(sizeof(uf2_block_t) == 512, "a UF2 block is 512 bytes");

#ifdef FRANK_HOST
static const uint8_t *const player_c_z = NULL, *const player_lua_z = NULL;
static const uint32_t player_c_z_size = 0, player_lua_z_size = 0;
#else
extern const uint8_t player_c_z[], player_lua_z[];   /* player_blob.S: the size, the CRC, the image deflated */
extern const uint32_t player_c_z_size, player_lua_z_size;
#endif

bool uf2_player_available(void) { return player_c_z_size > 8 && player_lua_z_size > 8; }

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t raw_size(const uint8_t *z) { return le32(z); }
uint32_t uf2_player_bytes(bool lua) {
    if (!uf2_player_available()) return 0;
    return raw_size(lua ? player_lua_z : player_c_z);
}

/* ---- the boards ---- */

static const char *own_video(void) {
#if FRANKDEV_VIDEO_VGA
    return "vga";
#elif FRANKDEV_VIDEO_PIO
    return "hdmi-pio";
#else
    return "hdmi";
#endif
}

/* players.txt: a line a board and video, made by tools/players.sh:
 *   M1 vga 4096 504 133 66 Murmulator 1 pinout, Pico 2 (M1P2)|VGA
 *   (board, video, flash KB, CPU MHz, PSRAM MHz, flash MHz, name|video's name);
 * '#' starts a comment */
int uf2_boards(uf2_board_t *out, int max) {
    int n = 0;
    if (max < 1) return 0;
    uf2_board_t *b = &out[n++];
    memset(b, 0, sizeof *b);
    snprintf(b->board, sizeof b->board, "%s", FRANK_BOARD_ID);
    snprintf(b->video, sizeof b->video, "%s", own_video());
    snprintf(b->name, sizeof b->name, "%s", FRANK_BOARD_NAME);
    snprintf(b->video_name, sizeof b->video_name, "%s, built in", !strcmp(b->video, "vga") ? "VGA" : !strcmp(b->video, "hdmi-pio") ? "HDMI (PIO)" : "HDMI");
#if defined(PICO_FLASH_SIZE_BYTES) && defined(FRANK_LAUNCHER_KB)   /* below frank-dev: launched from the card */
    b->flash_kb = (uint32_t)(PICO_FLASH_SIZE_BYTES) / 1024u - FRANK_LAUNCHER_KB - 4u;
#else
    b->flash_kb = 14u * 1024u - 4u;
#endif
    b->cpu_mhz = FRANK_CPU_MHZ, b->psram_mhz = FRANK_PSRAM_MHZ, b->flash_mhz = FRANK_FLASH_MHZ;
    FIL f;
    if (f_open(&f, UF2_PLAYERS_DIR "/players.txt", FA_READ) != FR_OK) return n;
    char line[160];
    while (n < max && f_gets(line, sizeof line, &f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        uf2_board_t t;
        memset(&t, 0, sizeof t);
        int used = 0;
        if (sscanf(line, "%3s %11s %u %u %u %u %n", t.board, t.video, &t.flash_kb, &t.cpu_mhz, &t.psram_mhz, &t.flash_mhz, &used) < 6)
            continue;
        char *rest = line + used, *bar = strchr(rest, '|');
        rest[strcspn(rest, "\r\n")] = 0;
        if (bar) *bar = 0, snprintf(t.video_name, sizeof t.video_name, "%s", bar + 1);
        snprintf(t.name, sizeof t.name, "%s", rest);
        snprintf(t.id, sizeof t.id, "%s-%s", t.board, t.video);
        char path[FSX_PATH];
        snprintf(path, sizeof path, UF2_PLAYERS_DIR "/%s-c.z", t.id);
        if (!fsx_exists(path)) continue;
        out[n++] = t;
    }
    f_close(&f);
    return n;
}

/* the player's image, inflated into PSRAM (freed by the caller): the one
 * built in (id ""), or a board's from the card */
static uint8_t *player_image(const char *id, bool lua, uint32_t *size) {
    if (id && id[0]) {
        char path[FSX_PATH];
        snprintf(path, sizeof path, UF2_PLAYERS_DIR "/%s-%s.z", id, lua ? "lua" : "c");
        FIL f;
        if (f_open(&f, path, FA_READ) != FR_OK) return NULL;
        const uint32_t zn = (uint32_t)f_size(&f);
        uint8_t *z = zn > 8 && zn < 4u * 1024 * 1024 ? frank_psram_malloc(zn) : NULL;
        UINT got = 0;
        if (z && (f_read(&f, z, zn, &got) != FR_OK || got != zn)) free(z), z = NULL;
        f_close(&f);
        if (!z) return NULL;
        *size = raw_size(z);
        uint8_t *img = *size < 8u * 1024 * 1024 ? frank_psram_malloc(*size) : NULL;
        if (img && (inflate_raw(z + 8, zn - 8, img, *size) != (long)*size || player_crc32(0, img, *size) != le32(z + 4)))
            free(img), img = NULL;
        free(z);
        return img;
    }
    const uint8_t *z = lua ? player_lua_z : player_c_z;
    const uint32_t zn = lua ? player_lua_z_size : player_c_z_size;
    *size = raw_size(z);
    uint8_t *img = frank_psram_malloc(*size);
    if (!img) return NULL;
    if (inflate_raw(z + 8, zn - 8, img, *size) != (long)*size || player_crc32(0, img, *size) != le32(z + 4)) {
        free(img);
        return NULL;
    }
    return img;
}

/* ---- the output, 8 blocks at a time ---- */

typedef struct {
    FIL f;
    uf2_block_t buf[8];
    int n;
    bool failed;
    uint32_t done, total;
    void (*progress)(uint32_t, uint32_t, void *);
    void *ctx;
} out_t;

static void flush(out_t *o) {
    UINT w;
    if (o->n && !o->failed && (f_write(&o->f, o->buf, (UINT)(o->n * 512), &w) != FR_OK || w != (UINT)(o->n * 512)))
        o->failed = true;
    o->n = 0;
}

static void block(out_t *o, uint32_t flags, uint32_t addr, uint32_t no, uint32_t nblocks, uint32_t family,
                  const void *data, uint32_t len, uint8_t fill) {
    uf2_block_t *b = &o->buf[o->n++];
    memset(b, 0, sizeof *b);
    b->magic0 = UF2_MAGIC0, b->magic1 = UF2_MAGIC1, b->magic_end = UF2_MAGIC_END;
    b->flags = flags, b->addr = addr, b->size = 256, b->blockno = no, b->nblocks = nblocks, b->family = family;
    memset(b->data, fill, 256);
    if (len) memcpy(b->data, data, len);
    if (o->n == 8) {
        flush(o);
        sys_poll();
        if (o->progress) o->progress(++o->done, o->total, o->ctx);
    }
}

/* the program's file: its size and CRC, reading it once */
static const char *measure(const char *path, uint32_t *size, uint32_t *crc) {
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return "The program cannot be read.";
    static uint8_t buf[4096];
    UINT n;
    *crc = 0, *size = 0;
    while (f_read(&f, buf, sizeof buf, &n) == FR_OK && n) {
        *crc = player_crc32(*crc, buf, n);
        *size += n;
        sys_poll();
    }
    f_close(&f);
    if (*size < 8 || *size > 12u * 1024 * 1024) return "The program is empty, or too big.";
    return NULL;
}

/* the player, the gap, the header, the program */
static const char *write_uf2(const uint8_t *player, uint32_t player_size, const char *prog, const char *out,
                             const player_app_t *hdr, uint32_t flash_limit, void (*progress)(uint32_t, uint32_t, void *),
                             void *ctx) {
    static out_t o;
    memset(&o, 0, sizeof o);
    o.progress = progress, o.ctx = ctx;
    const uint32_t app_at = PLAYER_APP_OFFSET(player_size);
    const uint32_t end = app_at + sizeof *hdr + hdr->size;
    const uint32_t nblocks = (end + 255) / 256;
    if (end > flash_limit) return "The program and the player do not fit that board's flash.";
    FIL in;
    if (f_open(&in, prog, FA_READ) != FR_OK) return "The program cannot be read.";
    if (f_open(&o.f, out, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        f_close(&in);
        return "The UF2 cannot be written there.";
    }
    o.total = (nblocks + 1 + 7) / 8;
    /* RP2350-E10: the absolute block picotool puts first, as it has it */
    static const uint8_t ext[4] = {0x04, 0xE3, 0x57, 0x99};
    block(&o, UF2_FLAG_FAMILY | UF2_FLAG_EXT, 0x10FFFF00u, 0, 2, FAMILY_ABSOLUTE, NULL, 0, 0xEF);
    memcpy(o.buf[o.n - 1].data + 256, ext, sizeof ext);
    uint32_t no = 0, at = 0;
    for (; at < player_size; at += 256, no++) {             /* the player */
        const uint32_t len = player_size - at < 256 ? player_size - at : 256;
        block(&o, UF2_FLAG_FAMILY, FLASH_BASE + at, no, nblocks, FAMILY_RP2350_ARM_S, player + at, len, 0xFF);
    }
    for (; at < app_at; at += 256, no++)                     /* up to the 4 KB boundary */
        block(&o, UF2_FLAG_FAMILY, FLASH_BASE + at, no, nblocks, FAMILY_RP2350_ARM_S, NULL, 0, 0xFF);
    block(&o, UF2_FLAG_FAMILY, FLASH_BASE + at, no++, nblocks, FAMILY_RP2350_ARM_S, hdr, sizeof *hdr, 0xFF);
    at += 256;
    static uint8_t chunk[256];
    for (; at < end; at += 256, no++) {                      /* the program */
        UINT n = 0;
        memset(chunk, 0xFF, sizeof chunk);
        if (f_read(&in, chunk, 256, &n) != FR_OK) o.failed = true;
        block(&o, UF2_FLAG_FAMILY, FLASH_BASE + at, no, nblocks, FAMILY_RP2350_ARM_S, chunk, 256, 0xFF);
    }
    flush(&o);
    f_close(&in);
    if (f_close(&o.f) != FR_OK) o.failed = true;
    if (progress) progress(o.total, o.total, ctx);
    if (o.failed) {
        f_unlink(out);
        return "Writing the UF2 failed: is the card full?";
    }
    return NULL;
}

/* ---- a Lua program: the script and the modules it requires ---- */

#define MAX_MODULES 64
#define MAX_TEXT (1024u * 1024u)

typedef struct {
    char name[64];             /* require's name; the script's file for the first */
    char path[FSX_PATH];
} lua_mod_t;

/* a file's text, NUL-terminated, in PSRAM (freed by the caller) */
static char *read_text(const char *path, uint32_t *size) {
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return NULL;
    const FSIZE_t n = f_size(&f);
    char *t = n <= MAX_TEXT ? frank_psram_malloc((size_t)n + 1) : NULL;
    UINT got = 0;
    if (t && (f_read(&f, t, (UINT)n, &got) != FR_OK || got != n)) free(t), t = NULL;
    f_close(&f);
    if (t) t[n] = 0, *size = (uint32_t)n;
    return t;
}

/* where require would find `name` at run time (lua_frank.h's LUA_PATH: next
 * to the script, then /frankdev/lua): false when it is none of these (the
 * libraries Lua has built in, fk) */
static bool find_module(const char *dir, const char *name, char *path) {
    char rel[96];
    snprintf(rel, sizeof rel, "%s", name);
    for (char *p = rel; *p; p++)
        if (*p == '.') *p = '/';
    const char *const bases[] = {dir, "/frankdev/lua"};
    for (int b = 0; b < 2; b++) {
        char f[140];
        snprintf(f, sizeof f, "%s.lua", rel);
        fsx_join(bases[b], f, path);
        if (fsx_exists(path)) return true;
        snprintf(f, sizeof f, "%s/init.lua", rel);
        fsx_join(bases[b], f, path);
        if (fsx_exists(path)) return true;
    }
    return false;
}

static bool is_word(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

/* names require finds without a file: Lua's libraries, fk (lfk.c) */
static bool built_in(const char *name) {
    static const char *const libs[] = {"string", "table", "math", "io", "os", "coroutine", "utf8", "debug", "package", "fk", "_G"};
    for (unsigned i = 0; i < sizeof libs / sizeof libs[0]; i++)
        if (!strcmp(name, libs[i])) return true;
    return false;
}

/* required, but no file for it anywhere require would look: said, not fatal
 * (the script may never take that path, or the card may have it later) */
#define MAX_MISSING 8
static char missing[MAX_MISSING][64];
static int nmissing;

/* require "x", require("x"), require 'x.y' in the text, comments skipped:
 * each new one found is added to the list */
static void scan_requires(const char *t, const char *dir, lua_mod_t *mods, int *n) {
    for (const char *p = t; *p; p++) {
        if (p[0] == '-' && p[1] == '-') {                     /* a comment: to the line's end, or a long one */
            if (p[2] == '[' && p[3] == '[') {
                const char *e = strstr(p + 4, "]]");
                if (!e) return;
                p = e + 1;
            } else {
                while (*p && *p != '\n') p++;
                if (!*p) return;
            }
            continue;
        }
        if (strncmp(p, "require", 7) || is_word(p[7]) ||
            (p > t && (is_word(p[-1]) || p[-1] == '.' || p[-1] == ':')))
            continue;
        const char *q = p + 7;
        while (*q == ' ' || *q == '\t') q++;
        if (*q == '(') q++;
        while (*q == ' ' || *q == '\t') q++;
        if (*q != '"' && *q != '\'') continue;
        const char quote = *q++;
        char name[64];
        int k = 0;
        while (*q && *q != quote && k < 63 && (is_word(*q) || *q == '.' || *q == '-')) name[k++] = *q++;
        name[k] = 0;
        if (*q != quote || !k) continue;
        bool seen = false;
        for (int i = 1; i < *n && !seen; i++) seen = !strcmp(mods[i].name, name);
        if (seen || *n == MAX_MODULES + 1 || built_in(name)) continue;
        if (!find_module(dir, name, mods[*n].path)) {
            bool known = false;
            for (int i = 0; i < nmissing && !known; i++) known = !strcmp(missing[i], name);
            if (!known && nmissing < MAX_MISSING) snprintf(missing[nmissing++], sizeof missing[0], "%s", name);
            continue;
        }
        snprintf(mods[*n].name, sizeof mods[*n].name, "%s", name);
        (*n)++;
    }
}

static bool put_entry(FIL *f, const char *name, const char *text, uint32_t size) {
    static const uint8_t zero[4];
    const player_lua_entry_t e = {(uint32_t)strlen(name) + 1, size};
    UINT w;
    return f_write(f, &e, sizeof e, &w) == FR_OK && f_write(f, name, e.name_len, &w) == FR_OK &&
           f_write(f, zero, PLAYER_PAD4(e.name_len) - e.name_len, &w) == FR_OK &&
           f_write(f, text, size, &w) == FR_OK && f_write(f, zero, PLAYER_PAD4(size) - size, &w) == FR_OK;
}

/* the script and its modules into `out` (player.h); "N modules: a, b" into info */
static const char *lua_bundle(const char *script, const char *dir, const char *out, char *info, size_t infolen) {
    lua_mod_t *mods = frank_psram_malloc(sizeof(lua_mod_t) * (MAX_MODULES + 1));   /* 21 KB: not SRAM's */
    if (!mods) return "Not enough memory for the module list.";
    int n = 1;
    nmissing = 0;
    snprintf(mods[0].name, sizeof mods[0].name, "%s", fsx_name(script));
    snprintf(mods[0].path, sizeof mods[0].path, "%s", script);
    FIL f;
    if (f_open(&f, out, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        free(mods);
        return "The program cannot be written to /tmp.";
    }
    UINT w;
    uint32_t count = 0;
    f_write(&f, &count, 4, &w);                 /* written again at the end */
    const char *why = NULL;
    for (int k = 0; k < n && !why; k++) {       /* the list grows as the texts are read */
        uint32_t size;
        char *t = read_text(mods[k].path, &size);
        if (!t) {
            why = k ? "A module cannot be read (or is over 1 MB)." : "The script cannot be read (or is over 1 MB).";
            break;
        }
        scan_requires(t, dir, mods, &n);
        if (!put_entry(&f, mods[k].name, t, size)) why = "Writing the program to /tmp failed.";
        free(t);
        sys_poll();
    }
    count = (uint32_t)n;
    if (!why && (f_lseek(&f, 0) != FR_OK || f_write(&f, &count, 4, &w) != FR_OK)) why = "Writing the program to /tmp failed.";
    f_close(&f);
    if (info && infolen) {
        int o = snprintf(info, infolen, n == 1 ? "no modules" : "%d module%s:", n - 1, n == 2 ? "" : "s");
        for (int k = 1; k < n && o > 0 && (size_t)o < infolen; k++)
            o += snprintf(info + o, infolen - (size_t)o, " %s%s", mods[k].name, k + 1 < n ? "," : "");
        if (nmissing && o > 0 && (size_t)o < infolen)
            o += snprintf(info + o, infolen - (size_t)o, "; not found, left to the card:");
        for (int k = 0; k < nmissing && o > 0 && (size_t)o < infolen; k++)
            o += snprintf(info + o, infolen - (size_t)o, " %s%s", missing[k], k + 1 < nmissing ? "," : "");
    }
    free(mods);
    return why;
}

/* ---- the whole ---- */

const char *uf2_make(const char *src, const char *out, const uf2_target_t *target,
                     void (*progress)(uint32_t, uint32_t, void *), void *ctx, char *info, size_t infolen) {
    if (info && infolen) info[0] = 0;
    /* the board: this one, or one whose players are on the card */
    static uf2_board_t boards[24];
    const int nb = uf2_boards(boards, 24);
    const uf2_board_t *board = &boards[0];
    if (target && target->id[0]) {
        board = NULL;
        for (int i = 1; i < nb && !board; i++)
            if (!strcmp(boards[i].id, target->id)) board = &boards[i];
        if (!board) return "There are no players on the card for that board (see /frankdev/players).";
    } else if (!uf2_player_available()) return "This build of frank-dev has no players for firmware.";
    const char *e = strrchr(src, '.');
    if (!e) return "A firmware is made from a C source, a project (.rsp), an object (.elf, .o) or a Lua script.";
    char dir[FSX_PATH];
    strcpy(dir, src);
    fsx_parent(dir);
    const bool lua = !strcasecmp(e, ".lua");
    /* the program: compiled and linked, or bundled, into /tmp; or the object given */
    static char prog[FSX_PATH];
    f_mkdir("/tmp");
    strcpy(prog, TMP_PROGRAM);
    if (lua) {
        const char *why = lua_bundle(src, dir, prog, info, infolen);
        if (why) {
            f_unlink(prog);
            return why;
        }
    } else if (!strcasecmp(e, ".c") || !strcasecmp(e, ".rsp")) {
        int r;
        if (!strcasecmp(e, ".rsp")) {
            r = cc_make_project(dir, src, prog);
        } else {
            char *argv[] = {"tcc", "-o", prog, (char *)src, NULL};
            r = cc_tcc(dir, 4, argv);
        }
        if (r) return "It does not compile.";
    } else if (!strcasecmp(e, ".elf") || !strcasecmp(e, ".o")) {
        strcpy(prog, src);
    } else {
        return "A firmware is made from a C source, a project (.rsp), an object (.elf, .o) or a Lua script.";
    }
    static player_app_t hdr;
    memset(&hdr, 0, sizeof hdr);
    hdr.magic = PLAYER_APP_MAGIC, hdr.version = PLAYER_APP_VERSION;
    hdr.kind = lua ? PLAYER_KIND_LUA : PLAYER_KIND_C;
    if (target) {   /* the clocks, where they differ from the board's own */
        if (target->cpu_mhz && target->cpu_mhz != board->cpu_mhz) hdr.cpu_mhz = target->cpu_mhz;
        if (target->psram_mhz && target->psram_mhz != board->psram_mhz) hdr.psram_mhz = target->psram_mhz;
        if (target->flash_mhz && target->flash_mhz != board->flash_mhz) hdr.flash_mhz = target->flash_mhz;
        /* a clock moved: the others given as well, as the player takes them from its build otherwise */
        if (hdr.cpu_mhz || hdr.psram_mhz || hdr.flash_mhz) {
            hdr.cpu_mhz = target->cpu_mhz ? target->cpu_mhz : board->cpu_mhz;
            hdr.psram_mhz = target->psram_mhz ? target->psram_mhz : board->psram_mhz;
            hdr.flash_mhz = target->flash_mhz ? target->flash_mhz : board->flash_mhz;
        }
    }
    const char *why = measure(prog, &hdr.size, &hdr.crc);
    if (!why) {
        const char *name = fsx_name(src);
        size_t n = strrchr(name, '.') ? (size_t)(strrchr(name, '.') - name) : strlen(name);
        if (n > sizeof hdr.name - 1) n = sizeof hdr.name - 1;
        memcpy(hdr.name, name, n);
        snprintf(hdr.dir, sizeof hdr.dir, "%s", dir);
        uint32_t psize;
        uint8_t *player = player_image(board->id, lua, &psize);
        if (!player) why = board->id[0] ? "That board's player on the card cannot be read or unpacked." : "The player cannot be unpacked (not enough PSRAM?).";
        else why = write_uf2(player, psize, prog, out, &hdr, board->flash_kb * 1024u, progress, ctx);
        free(player);
    }
    if (!strcmp(prog, TMP_PROGRAM)) f_unlink(prog);
    return why;
}
