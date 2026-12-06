/*
 * frank-dev — file system helpers over FatFs: paths, directory listings,
 * copying and deleting trees.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Paths are UTF-8 as FatFs takes them (FF_LFN_UNICODE 2), absolute, '/'
 * separated, without the volume: "/", "/src/games". The user sees and types
 * them DOS-style: "C:\SRC\GAMES"; fsx_join takes either form.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ff.h"

#define FSX_PATH 256

/* base + rel -> out (absolute, normalised: "." and ".." resolved). rel may be
 * absolute ("/x", "\x", "C:\x", "C:x"), relative, UTF-8. */
void fsx_join(const char *base, const char *rel, char *out);
/* "/src/x" -> "C:\src\x" (the case is kept) */
void fsx_display(const char *path, char *out, int cap);
/* the last element of a path ("" for "/") */
const char *fsx_name(const char *path);
/* the parent of an absolute path, in place */
void fsx_parent(char *path);
bool fsx_is_dir(const char *path);
bool fsx_exists(const char *path);

/* A directory read whole: entries sorted, ".." first (but not at the root). */
typedef struct {
    char *name;        /* UTF-8, in the listing's pool */
    uint16_t width;    /* the name's length in characters (cells) */
    uint32_t size;    /* bytes (files over 4 GB show as 4 GB) */
    uint16_t date, time;   /* FatFs's packed date and time */
    uint8_t attr;      /* AM_DIR, AM_RDO, AM_HID, AM_SYS, AM_ARC */
    uint8_t mark;
} fsx_entry_t;

typedef enum { FSX_BY_NAME, FSX_BY_EXT, FSX_BY_TIME, FSX_BY_SIZE, FSX_UNSORTED } fsx_sort_t;

typedef struct {
    fsx_entry_t *e;
    int n, cap;
    char *pool;
    int pool_used, pool_cap;
} fsx_list_t;

/* FR_OK, or the FatFs error (the list is then empty) */
FRESULT fsx_list_read(fsx_list_t *l, const char *path, bool show_hidden);
void fsx_list_sort(fsx_list_t *l, fsx_sort_t by);
void fsx_list_free(fsx_list_t *l);

/* Copy (or move) a file or a whole directory into dst (the full target path).
 * The callback reports progress and asks about existing files; returns
 * FR_OK, FR_DENIED for "cancelled", or the FatFs error. */
typedef struct {
    /* the file being copied, bytes done of it and its size; false: cancel */
    bool (*progress)(void *ctx, const char *src, uint64_t done, uint64_t size);
    /* dst exists: 0 overwrite, 1 overwrite all, 2 skip, 3 cancel */
    int (*exists)(void *ctx, const char *dst);
    void *ctx;
    bool overwrite_all;
    uint32_t files, dirs;
    uint64_t bytes;
} fsx_op_t;
FRESULT fsx_copy(fsx_op_t *op, const char *src, const char *dst);
/* rename when it can, copy and delete when it must (not across volumes here) */
FRESULT fsx_move(fsx_op_t *op, const char *src, const char *dst);
/* delete a file or a directory with everything in it */
FRESULT fsx_delete(fsx_op_t *op, const char *path);
const char *fsx_error(FRESULT r);
