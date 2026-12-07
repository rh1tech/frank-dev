/*
 * frank-dev — the gcc command: gcc 2.95.3 on the board. A C file goes through
 * TinyCC's preprocessor (tcc -E, with __GCC295__ defined for the headers),
 * gcc 2.95.3's cc1 (GCC295_CC1, a program on the card: third_party/gcc-2.95.3,
 * tools/gcc295) and fkas (fkas.c) to an object; TinyCC links the objects into
 * a program the board runs (run x.elf), as the IDE's projects are linked.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 *   gcc [-O0|-O1|-O2|-Os] [-c|-S|-E] [-o OUT] [-Idir] [-Dname[=v]] [-Uname] [-include F] [-w] [-v] FILE... [@RSP]
 *
 * @RSP: a response file, more of the same separated by spaces and lines ('#'
 * starts a comment); its relative names are taken from the current directory.
 *
 * FILE: .c (compiled), .s (assembled), .o or .elf (linked). -c, -S and -E stop
 * after the object, the assembly or the preprocessed source, written next to
 * the source's name in the current directory (or to -o with one file).
 */
#include "gcc295.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "api/prog.h"
#include "cc.h"
#include "fkas.h"
#include "ff.h"
#include "fs/fsx.h"
#include "pico/stdlib.h"
#include "term/term.h"

#define MAXFILES 160
/* cc1's stack: 25 KB for most of DOOM, over 64 KB for sha1.c at -O1, over
 * 256 KB for the ZX Spectrum's Z80.c at -O2 (its one huge opcode switch:
 * the stack limit stopped it, "Stack overflow"). In PSRAM; less when there
 * is not that much (cc_run_stack). */
#define GCC295_STACK (1024 * 1024)
#define MAXOPTS 40
#define MAXARGS 400

/* -v: each step, on the screen and on the console (a log survives a hang) */
static void step(const char *fmt, const char *a, const char *b) {
    term_printf(fmt, a, b);
    printf(fmt, a, b);
}

static char *read_file(const char *path, uint32_t *len) {
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return NULL;
    const uint32_t n = (uint32_t)f_size(&f);
    char *buf = malloc(n + 1);
    UINT r = 0;
    if (buf && f_read(&f, buf, n, &r) == FR_OK && r == n) {
        buf[n] = 0;
        if (len) *len = n;
    } else {
        free(buf);
        buf = NULL;
    }
    f_close(&f);
    return buf;
}

static bool write_file(const char *path, const void *p, uint32_t n) {
    FIL f;
    if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    UINT w = 0;
    const bool ok = f_write(&f, p, n, &w) == FR_OK && w == n;
    return f_close(&f) == FR_OK && ok;
}

/* TinyCC's line markers ("# 7 \"file\" 2") without the enter/leave flags:
 * tcc -E leaves files it never marked as entered, which cc1 rejects; the
 * file names and lines, all cc1's messages need, stay */
static bool strip_line_flags(const char *path) {
    uint32_t n;
    char *src = read_file(path, &n);
    if (!src) return false;
    char *w = src;
    for (char *r = src; *r;) {
        char *e = strchr(r, '\n');
        const size_t len = e ? (size_t)(e - r + 1) : strlen(r);
        if (r[0] == '#' && r[1] == ' ') {
            char *q = NULL;   /* the line's last quote */
            for (char *c = r; c < r + len; c++)
                if (*c == '"') q = c;
            if (q) {
                memmove(w, r, (size_t)(q - r + 1));
                w += q - r + 1;
                *w++ = '\n';
                r += len;
                continue;
            }
        }
        memmove(w, r, len);
        w += len, r += len;
    }
    const bool ok = write_file(path, src, (uint32_t)(w - src));
    free(src);
    return ok;
}

/* name.ext with another extension, in dir (the current directory) */
static void swap_ext(const char *cwd, const char *file, const char *ext, char *out) {
    char base[FSX_PATH];
    snprintf(base, sizeof base, "%s", fsx_name(file));
    char *d = strrchr(base, '.');
    if (d) *d = 0;
    char rel[FSX_PATH + 8];
    snprintf(rel, sizeof rel, "%s%s", base, ext);
    fsx_join(cwd, rel, out);
}

static const char *ext_of(const char *f) {
    const char *d = strrchr(f, '.');
    return d ? d : "";
}

/* the assembly in path_s to an object in path_o */
static int assemble(const char *path_s, const char *path_o, const char *shown) {
    uint32_t n;
    char *src = read_file(path_s, &n);
    if (!src) {
        term_printf("gcc: cannot read %s\n", path_s);
        return 1;
    }
    uint8_t *obj = NULL;
    uint32_t len = 0;
    char *errs = NULL;
    const int r = fkas_assemble(src, shown, &obj, &len, &errs);
    free(src);
    if (r) {
        term_puts(errs ? errs : "gcc: the assembler failed\n");
        free(errs);
        return 1;
    }
    free(errs);
    const bool ok = write_file(path_o, obj, len);
    free(obj);
    if (!ok) {
        term_printf("gcc: cannot write %s\n", path_o);
        return 1;
    }
    return 0;
}

/* argv with an @file replaced by its words: *out (malloc'd, the words in *text) */
static int expand(const char *cwd, int argc, char **argv, char ***out, char **text) {
    char **v = malloc(MAXARGS * sizeof *v);
    int n = 0;
    *text = NULL;
    if (!v) return -1;
    for (int i = 0; i < argc && n < MAXARGS; i++) {
        if (argv[i][0] != '@' || *text) {
            v[n++] = argv[i];
            continue;
        }
        char path[FSX_PATH];
        fsx_join(cwd, argv[i] + 1, path);
        char *t = read_file(path, NULL);
        if (!t) {
            term_printf("gcc: cannot read %s\n", argv[i] + 1);
            free(v);
            return -1;
        }
        *text = t;   /* one response file */
        for (char *p = t; *p && n < MAXARGS;) {
            while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
            if (*p == '#') {
                while (*p && *p != '\n') p++;
                continue;
            }
            if (!*p) break;
            v[n++] = p;
            while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
            if (*p) *p++ = 0;
        }
    }
    *out = v;
    return n;
}

static int gcc_main(const char *cwd, int argc, char **argv);

int cc_gcc(const char *cwd, int argc, char **argv) {
    char **v, *text;
    const int n = expand(cwd, argc, argv, &v, &text);
    if (n < 0) return 1;
    const int r = gcc_main(cwd, n, v);
    free(v);
    free(text);
    return r;
}

static int gcc_main(const char *cwd, int argc, char **argv) {
    const char *opt = "-O2", *out = NULL;
    char stop = 0;                     /* 'c', 'S', 'E' or 0: link */
    bool verbose = false, quiet_warn = false;
    char *pp_opts[MAXOPTS];
    int npp = 0;
    char *files[MAXFILES];
    int nfiles = 0;
    for (int i = 1; i < argc; i++) {
        char *a = argv[i];
        if (!strcmp(a, "-o") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(a, "-c") || !strcmp(a, "-S") || !strcmp(a, "-E")) stop = a[1];
        else if (!strncmp(a, "-O", 2)) opt = a;
        else if (!strcmp(a, "-v")) verbose = true;
        else if (!strcmp(a, "-w")) quiet_warn = true;
        else if (!strcmp(a, "-g")) {
            /* no debug information */
        } else if ((!strncmp(a, "-I", 2) || !strncmp(a, "-D", 2) || !strncmp(a, "-U", 2)) && npp < MAXOPTS)
            pp_opts[npp++] = a;
        else if (!strcmp(a, "-include") && i + 1 < argc && npp < MAXOPTS - 1)
            pp_opts[npp++] = a, pp_opts[npp++] = argv[++i];
        else if (a[0] == '-') {
            term_printf("gcc: unknown option %s\n", a);
            return 1;
        } else if (nfiles < MAXFILES)
            files[nfiles++] = a;
    }
    if (!nfiles) {
        term_puts("gcc [-O2] [-c|-S|-E] [-o OUT] [-Idir] [-Dname] [-v] FILE.c|.s|.o...\n"
                  "  gcc 2.95.3 (Thumb-1): cc1 from " GCC295_CC1 "\n");
        return 1;
    }
    if (out && stop && nfiles > 1) {
        term_puts("gcc: -o with -c, -S or -E takes one file\n");
        return 1;
    }
    char cc1[FSX_PATH];
    fsx_join("/", GCC295_CC1, cc1);
    f_mkdir("/tmp");

    char (*objs)[FSX_PATH] = malloc(MAXFILES * sizeof *objs);   /* PSRAM: it is 40 KB */
    if (!objs) {
        term_puts("gcc: out of memory\n");
        return 1;
    }
    int nobjs = 0, errors = 0;
    const uint32_t t0 = time_us_32();
    for (int k = 0; k < nfiles && !errors; k++) {
        char src[FSX_PATH];
        fsx_join(cwd, files[k], src);
        const char *e = ext_of(files[k]);
        if (!strcasecmp(e, ".o") || !strcasecmp(e, ".elf")) {
            snprintf(objs[nobjs++], FSX_PATH, "%s", src);
            continue;
        }
        if (!fsx_exists(src)) {
            term_printf("gcc: %s: no such file\n", files[k]);
            errors++;
            break;
        }
        char path_i[FSX_PATH], path_s[FSX_PATH], path_o[FSX_PATH];
        snprintf(path_i, sizeof path_i, "/tmp/gcc%d.i", k);
        snprintf(path_s, sizeof path_s, "/tmp/gcc%d.s", k);
        snprintf(path_o, sizeof path_o, "/tmp/gcc%d.o", k);
        if (stop == 'E') out ? fsx_join(cwd, out, path_i) : swap_ext(cwd, files[k], ".i", path_i);
        if (stop == 'S') out ? fsx_join(cwd, out, path_s) : swap_ext(cwd, files[k], ".s", path_s);
        if (stop == 'c') out ? fsx_join(cwd, out, path_o) : swap_ext(cwd, files[k], ".o", path_o);
        if (!strcasecmp(e, ".c")) {
            /* the preprocessor: TinyCC's */
            char *v[MAXOPTS + 12];
            int n = 0;
            v[n++] = "tcc";
            v[n++] = "-E";
            v[n++] = "-D__GCC295__";
            v[n++] = "-D__GNUC__=2";        /* the compiler is gcc 2.95: code that asks gets */
            v[n++] = "-D__GNUC_MINOR__=95"; /* __attribute__((packed)) and the rest (DOOM's WAD) */
            for (int i = 0; i < npp; i++) v[n++] = pp_opts[i];
            v[n++] = src;
            v[n++] = "-o";
            v[n++] = path_i;
            v[n] = NULL;
            if (verbose) step("gcc: tcc -E %s%s\n", files[k], "");
            if (cc_tcc(cwd, n, v) || !strip_line_flags(path_i)) {
                errors++;
                break;
            }
            if (stop == 'E') continue;
            /* the compiler proper: gcc 2.95.3's cc1, a program */
            n = 0;
            v[n++] = cc1;
            v[n++] = "-quiet";
            v[n++] = (char *)opt;
            if (strcmp(opt, "-O0")) {
                v[n++] = "-fomit-frame-pointer";
                /* one of these -O2 passes miscompiles SDLPoP's seg009.c (its
                   resources fail to load); without them it is right */
                v[n++] = "-fno-gcse";
                v[n++] = "-fno-strength-reduce";
                v[n++] = "-fno-rerun-loop-opt";
                v[n++] = "-fno-regmove";
                v[n++] = "-fno-caller-saves";
            }
            if (quiet_warn) v[n++] = "-w";
            v[n++] = "-dumpbase";
            v[n++] = files[k];
            v[n++] = path_i;
            v[n++] = "-o";
            v[n++] = path_s;
            v[n] = NULL;
            if (verbose) step("gcc: cc1 %s %s\n", opt, files[k]);
            heap_failed = false;
            int r = cc_run_stack("/", n, v, GCC295_STACK);
            if (r && heap_failed && strcmp(opt, "-O0")) {
                /* out of memory, not an error in the source: gcc 2.95's global
                 * register allocator (-O1 and up) needs memory by the square
                 * of a function's registers, more than the board has for a
                 * huge one (the Spectrum's Z80.c, 8 MB). This file at -O0. */
                term_printf("gcc: %s does not fit in memory at %s: compiled at -O0\n", files[k], opt);
                v[2] = "-O0";
                int m = 3;                  /* drop the -f options: -O0 takes none */
                while (m < n && !strncmp(v[m], "-f", 2)) m++;
                memmove(&v[3], &v[m], (size_t)(n - m + 1) * sizeof v[0]);
                n -= m - 3;
                heap_failed = false;
                r = cc_run_stack("/", n, v, GCC295_STACK);
            }
            f_unlink(path_i);
            if (r) {
                errors++;
                break;
            }
            if (stop == 'S') continue;
        } else if (strcasecmp(e, ".s")) {
            term_printf("gcc: %s: not a .c, .s, .o or .elf file\n", files[k]);
            errors++;
            break;
        } else {
            snprintf(path_s, sizeof path_s, "%s", src);
        }
        /* the assembler: fkas, here */
        if (verbose) step("gcc: as %s%s\n", files[k], "");
        if (assemble(path_s, path_o, files[k])) errors++;
        if (!strcasecmp(e, ".c")) f_unlink(path_s);
        if (!errors && !stop) snprintf(objs[nobjs++], FSX_PATH, "%s", path_o);
    }
    if (!errors && !stop) {
        /* the link: TinyCC's, into one object the board runs */
        char path_out[FSX_PATH];
        fsx_join(cwd, out ? out : "a.elf", path_out);
        char *v[MAXFILES + 4];
        int n = 0;
        v[n++] = "tcc";
        for (int i = 0; i < nobjs; i++) v[n++] = objs[i];
        v[n++] = "-o";
        v[n++] = path_out;
        v[n] = NULL;
        if (verbose) step("gcc: link %s%s\n", out ? out : "a.elf", "");
        if (cc_tcc(cwd, n, v)) errors++;
        for (int i = 0; i < nobjs; i++)
            if (!strncmp(objs[i], "/tmp/gcc", 8)) f_unlink(objs[i]);
    }
    free(objs);
    if (verbose || errors)
        term_printf("gcc: %s, %lu.%01lu s\n", errors ? "failed" : "done", (unsigned long)((time_us_32() - t0) / 1000000),
                    (unsigned long)((time_us_32() - t0) / 100000 % 10));
    return errors ? 1 : 0;
}
