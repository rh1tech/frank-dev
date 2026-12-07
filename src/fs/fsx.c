/*
 * frank-dev — file system helpers (see fsx.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fsx.h"

#include <stdlib.h>
#include <string.h>

#include "frank/platform.h"
#include "frank/storage.h"
#include "sys/sys.h"
#include "util/text.h"

/* ---- drives ---- */

int fsx_drive(const char *path) {
    return path[0] >= '1' && path[0] < '0' + FSX_DRIVES && path[1] == ':' ? path[0] - '0' : 0;
}

const char *fsx_root(int drive) { return drive == 1 ? "1:/" : "/"; }

bool fsx_is_root(const char *path) {
    if (path[1] == ':') path += 2;
    return path[0] == '/' && !path[1];
}

char fsx_letter(int drive) { return (char)('C' + drive); }

bool fsx_drive_ready(int drive) { return drive == 0 ? true : drive == 1 ? frank_usb_disk_mounted() : false; }

int fsx_drives_poll(void) {
    const int r = frank_usb_disk_poll();
    return r > 0 ? 2 : r < 0 ? -2 : 0;
}

void fsx_drive_eject(int drive) {
    if (drive == 1) frank_usb_disk_eject();
}

/* ---- paths ---- */

void fsx_join(const char *base, const char *rel, char *out) {
    char tmp[FSX_PATH * 2];
    int drive = fsx_drive(base);
    /* "D:x" and "D:\x" both mean the drive's root (no directory kept per drive);
     * "1:/x" is a path of ours coming back */
    if (rel[0] && rel[1] == ':' && ((rel[0] | 0x20) >= 'a' && (rel[0] | 0x20) <= 'z')) {
        const int d = (rel[0] | 0x20) - 'c';
        drive = d >= 0 && d < FSX_DRIVES ? d : 0;
        rel += 2, base = "/";
    } else if (rel[0] >= '0' && rel[0] <= '9' && rel[1] == ':') {
        drive = rel[0] - '0' < FSX_DRIVES ? rel[0] - '0' : 0;
        rel += 2, base = "/";
    }
    if (base[1] == ':') base += 2;
    if (rel[0] == '/' || rel[0] == '\\') tmp[0] = 0;
    else strncpy(tmp, base, FSX_PATH), tmp[FSX_PATH] = 0;
    size_t n = strlen(tmp);
    if (n + 1 < sizeof tmp) tmp[n++] = '/', tmp[n] = 0;
    strncat(tmp, rel, sizeof tmp - n - 1);
    /* normalise: split at / and \, resolve . and .. */
    char *seg[64];
    int ns = 0;
    for (char *p = tmp; *p;) {
        while (*p == '/' || *p == '\\') *p++ = 0;
        if (!*p) break;
        char *s = p;
        while (*p && *p != '/' && *p != '\\') p++;
        if (*p) *p++ = 0;
        if (!strcmp(s, ".")) continue;
        if (!strcmp(s, "..")) {
            if (ns) ns--;
            continue;
        }
        if (ns < 64) seg[ns++] = s;
    }
    int o = 0;
    if (drive) out[o++] = (char)('0' + drive), out[o++] = ':';
    const int start = o;
    out[o] = '/', out[o + 1] = 0;
    for (int i = 0; i < ns; i++) {
        const int l = (int)strlen(seg[i]);
        if (o + 1 + l >= FSX_PATH) break;
        out[o++] = '/';
        memcpy(&out[o], seg[i], (size_t)l);
        o += l;
        out[o] = 0;
    }
    if (o == start) out[start] = '/', out[start + 1] = 0;
}

void fsx_display(const char *path, char *out, int cap) {
    int o = 0;
    out[o++] = fsx_letter(fsx_drive(path)), out[o++] = ':';
    if (path[1] == ':') path += 2;
    for (const char *p = path; *p && o < cap - 1; p++) out[o++] = *p == '/' ? '\\' : *p;
    if (o == 2 && o < cap - 1) out[o++] = '\\';
    out[o] = 0;
}

const char *fsx_name(const char *path) {
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

void fsx_parent(char *path) {
    char *p = path[1] == ':' ? path + 2 : path;
    char *s = strrchr(p, '/');
    if (!s || s == p) p[0] = '/', p[1] = 0;
    else *s = 0;
}

bool fsx_is_dir(const char *path) {
    if (fsx_is_root(path)) return fsx_drive_ready(fsx_drive(path));
    FILINFO fi;
    return f_stat(path, &fi) == FR_OK && (fi.fattrib & AM_DIR);
}

bool fsx_exists(const char *path) {
    if (fsx_is_root(path)) return fsx_drive_ready(fsx_drive(path));
    FILINFO fi;
    return f_stat(path, &fi) == FR_OK;
}

/* ---- listings ---- */

static char *pool_add(fsx_list_t *l, const char *s) {
    const int n = (int)strlen(s) + 1;
    if (l->pool_used + n > l->pool_cap) return NULL;
    char *p = l->pool + l->pool_used;
    memcpy(p, s, (size_t)n);
    l->pool_used += n;
    return p;
}

static bool add(fsx_list_t *l, const char *name, uint32_t size, uint16_t date, uint16_t time, uint8_t attr) {
    if (l->n == l->cap) {
        const int nc = l->cap ? l->cap * 2 : 256;
        fsx_entry_t *ne = realloc(l->e, (size_t)nc * sizeof *ne);
        if (!ne) return false;
        l->e = ne, l->cap = nc;
    }
    fsx_entry_t *e = &l->e[l->n];
    e->name = pool_add(l, name);
    if (!e->name) return false;
    e->width = (uint16_t)utf8_len(name);
    e->size = size, e->date = date, e->time = time, e->attr = attr, e->mark = 0;
    l->n++;
    return true;
}

FRESULT fsx_list_read(fsx_list_t *l, const char *path, bool show_hidden) {
    fsx_list_free(l);
    l->pool_cap = 64 * 1024;
    l->pool = malloc((size_t)l->pool_cap);
    if (!l->pool) return FR_NOT_ENOUGH_CORE;
    if (!fsx_is_root(path)) add(l, "..", 0, 0, 0, AM_DIR);
    FFDIR d;
    FRESULT r = f_opendir(&d, path);
    if (r != FR_OK) return r;
    FILINFO fi;
    while ((r = f_readdir(&d, &fi)) == FR_OK && fi.fname[0]) {
        /* hidden: the attribute, and dot-files (macOS leaves .Spotlight-V100, ._x) */
        if (!show_hidden && ((fi.fattrib & (AM_HID | AM_SYS)) || fi.fname[0] == '.')) continue;
        if (l->pool_used + 2 * FSX_PATH > l->pool_cap) {
            /* a bigger pool: the entries point into it, so they move with it */
            char *np = realloc(l->pool, (size_t)l->pool_cap * 2);
            if (!np) break;
            for (int i = 0; i < l->n; i++) l->e[i].name = np + (l->e[i].name - l->pool);
            l->pool = np, l->pool_cap *= 2;
        }
        if (!add(l, fi.fname, fi.fsize > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)fi.fsize, fi.fdate, fi.ftime, fi.fattrib))
            break;
        if ((l->n & 63) == 0) sys_poll();
    }
    f_closedir(&d);
    return r;
}

static fsx_sort_t sort_by;

static const char *ext_of(const char *n) {
    const char *d = strrchr(n, '.');
    return d && d != n ? d + 1 : "";
}

static int ci_cmp(const char *a, const char *b) {
    for (;; a++, b++) {
        int ca = (uint8_t)*a, cb = (uint8_t)*b;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb || !ca) return ca - cb;
    }
}

static int cmp(const void *pa, const void *pb) {
    const fsx_entry_t *a = pa, *b = pb;
    if (!strcmp(a->name, "..")) return -1;
    if (!strcmp(b->name, "..")) return 1;
    const int da = (a->attr & AM_DIR) != 0, db = (b->attr & AM_DIR) != 0;
    if (da != db) return db - da;                  /* directories first */
    int r = 0;
    switch (sort_by) {
        case FSX_BY_EXT: r = ci_cmp(ext_of(a->name), ext_of(b->name)); break;
        case FSX_BY_TIME: {
            const uint32_t ta = (uint32_t)a->date << 16 | a->time, tb = (uint32_t)b->date << 16 | b->time;
            r = ta < tb ? 1 : ta > tb ? -1 : 0;      /* newest first */
            break;
        }
        case FSX_BY_SIZE: r = a->size < b->size ? 1 : a->size > b->size ? -1 : 0; break;
        default: break;
    }
    return r ? r : ci_cmp(a->name, b->name);
}

void fsx_list_sort(fsx_list_t *l, fsx_sort_t by) {
    if (by == FSX_UNSORTED || l->n < 2) return;
    sort_by = by;
    qsort(l->e, (size_t)l->n, sizeof *l->e, cmp);
}

void fsx_list_free(fsx_list_t *l) {
    free(l->e);
    free(l->pool);
    memset(l, 0, sizeof *l);
}

/* ---- copy, move, delete ---- */

/* SRAM (the SD driver's DMA must not touch PSRAM), taken from the heap only while copying */
#define COPY_BUF (32 * 1024)

static FRESULT copy_file(fsx_op_t *op, const char *src, const char *dst) {
    if (fsx_exists(dst) && !op->overwrite_all) {
        const int a = op->exists ? op->exists(op->ctx, dst) : 0;
        if (a == 3) return FR_DENIED;
        if (a == 2) return FR_OK;
        if (a == 1) op->overwrite_all = true;
    }
    FIL in, out;
    FRESULT r = f_open(&in, src, FA_READ);
    if (r != FR_OK) return r;
    r = f_open(&out, dst, FA_CREATE_ALWAYS | FA_WRITE);
    if (r != FR_OK) {
        f_close(&in);
        return r;
    }
    size_t cap = COPY_BUF;
    uint8_t *copy_buf = frank_sram_malloc(cap);
    if (!copy_buf) cap = 4096, copy_buf = frank_sram_malloc(cap);
    if (!copy_buf) {
        f_close(&in);
        f_close(&out);
        f_unlink(dst);
        return FR_NOT_ENOUGH_CORE;
    }
    const uint64_t size = f_size(&in);
    uint64_t done = 0;
    frank_crumb(STAGE_FILEOP, 0);
    while (r == FR_OK) {
        UINT nr = 0, nw = 0;
        r = f_read(&in, copy_buf, (UINT)cap, &nr);
        if (r != FR_OK || !nr) break;
        r = f_write(&out, copy_buf, nr, &nw);
        if (r == FR_OK && nw != nr) r = FR_DENIED + 100;    /* the card is full */
        done += nr;
        sys_poll();
        if (op->progress && !op->progress(op->ctx, src, done, size)) r = FR_DENIED;
    }
    free(copy_buf);
    f_close(&in);
    f_close(&out);
    if (r == FR_DENIED + 100) r = FR_DENIED;
    /* (no f_utime: frank-sdk builds FatFs with FF_USE_CHMOD 0, so a copy
     * carries the time it was made) */
    if (r != FR_OK) f_unlink(dst);
    else op->files++, op->bytes += done;
    return r;
}

FRESULT fsx_copy(fsx_op_t *op, const char *src, const char *dst) {
    if (!fsx_drive_ready(fsx_drive(src)) || !fsx_drive_ready(fsx_drive(dst))) return FR_NOT_ENABLED;
    if (!fsx_is_dir(src)) return copy_file(op, src, dst);
    /* never into itself (and the root contains everything) */
    const size_t ls = strlen(src);
    if (fsx_is_root(src) || (!strncmp(dst, src, ls) && (dst[ls] == '/' || !dst[ls]))) return FR_INVALID_NAME;
    FRESULT r = f_mkdir(dst);
    if (r != FR_OK && r != FR_EXIST) return r;
    op->dirs++;
    FFDIR d;
    r = f_opendir(&d, src);
    if (r != FR_OK) return r;
    FILINFO fi;
    char *s = malloc(FSX_PATH * 2);
    if (!s) {
        f_closedir(&d);
        return FR_NOT_ENOUGH_CORE;
    }
    char *t = s + FSX_PATH;
    while ((r = f_readdir(&d, &fi)) == FR_OK && fi.fname[0]) {
        fsx_join(src, fi.fname, s);
        fsx_join(dst, fi.fname, t);
        r = fsx_copy(op, s, t);
        if (r != FR_OK) break;
    }
    free(s);
    f_closedir(&d);
    return r;
}

FRESULT fsx_delete(fsx_op_t *op, const char *path) {
    FILINFO fi;
    FRESULT r = f_stat(path, &fi);
    if (r != FR_OK) return r;
    if (fi.fattrib & AM_DIR) {
        FFDIR d;
        r = f_opendir(&d, path);
        if (r != FR_OK) return r;
        char *s = malloc(FSX_PATH);
        if (!s) {
            f_closedir(&d);
            return FR_NOT_ENOUGH_CORE;
        }
        while ((r = f_readdir(&d, &fi)) == FR_OK && fi.fname[0]) {
            fsx_join(path, fi.fname, s);
            r = fsx_delete(op, s);
            if (r != FR_OK) break;
        }
        free(s);
        f_closedir(&d);
        if (r != FR_OK) return r;
        op->dirs++;
    } else {
        op->files++;
    }
    sys_poll();
    if (op->progress && !op->progress(op->ctx, path, 0, 0)) return FR_DENIED;
    return f_unlink(path);
}

FRESULT fsx_move(fsx_op_t *op, const char *src, const char *dst) {
    if (!fsx_drive_ready(fsx_drive(src)) || !fsx_drive_ready(fsx_drive(dst))) return FR_NOT_ENABLED;
    if (fsx_exists(dst) && !op->overwrite_all) {
        const int a = op->exists ? op->exists(op->ctx, dst) : 0;
        if (a == 3) return FR_DENIED;
        if (a == 2) return FR_OK;
        if (a == 1) op->overwrite_all = true;
    }
    if (fsx_exists(dst) && !fsx_is_dir(dst)) f_unlink(dst);
    if (fsx_drive(src) != fsx_drive(dst)) {
        /* another drive: f_rename cannot (it keeps the old path's volume) */
        const bool all = op->overwrite_all;
        op->overwrite_all = true;                   /* asked above already */
        FRESULT r = fsx_copy(op, src, dst);
        op->overwrite_all = all;
        if (r != FR_OK) return r;
        fsx_op_t del = {.progress = op->progress, .ctx = op->ctx};
        return fsx_delete(&del, src);
    }
    FRESULT r = f_rename(src, dst);
    if (r == FR_OK) op->files++;
    return r;
}

const char *fsx_error(FRESULT r) {
    static const char *const msg[] = {
        "OK", "Disk error", "Internal error", "The card is not ready", "No such file", "No such path",
        "Invalid name", "Access denied (or the card is full)", "Already exists", "Invalid object",
        "Write protected", "Invalid drive", "Not mounted", "No file system", "Format aborted", "Timeout",
        "Locked", "Not enough memory", "Too many open files", "Invalid parameter",
    };
    return (unsigned)r < sizeof msg / sizeof msg[0] ? msg[r] : "Error";
}
