/*
 * frank-dev — the languages on the card (see lang.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * languages.ini, a section a language:
 *
 *   [python]                     the command: "python", "python x.py"
 *   name = MicroPython 1.24
 *   elf = micropython.elf        in /frankdev/lang (or a full path)
 *   ext = .py                    Enter, run and Ctrl+F9 on these
 *   stack = 64                   KB (more: on a stack in PSRAM)
 *   repl = yes
 *   build = gcc                  no interpreter: the firmware's gcc builds it
 *                                (gcc -o OUT.elf SCRIPT: assembly, by fkas), then it runs
 *   output = c                   the interpreter is a translator: it writes C
 *   cflags = -I/frankdev/lang/x  (SCRIPT OUT.c), which TinyCC then runs with
 *                                these flags (Pascal: p2c)
 *   case = yes                   no: keywords in any case
 *   comment = #                  up to two line comments ("REM" is a word)
 *   block = """ """              up to two block comment pairs
 *   strings = "'
 *   keywords = and as assert ... (the line again for more)
 *
 * A line starting with ; or # is a comment (not after a value: "comment = ;"
 * is Lisp's). The file is kept in PSRAM, cut into the strings lang_t points at.
 */
#include "lang.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "api/prog.h"
#include "cc/cc.h"
#include "cc/gcc295.h"
#include "ff.h"
#include "pico/stdlib.h"
#include "frank/platform.h"
#include "fs/fsx.h"
#include "term/term.h"

static lang_t *langs;               /* LANG_MAX of them, in PSRAM (the keywords are many) */
static int nlang;
static char *text;                  /* the file, cut up */
static WORD ini_date, ini_time;
static FSIZE_t ini_size;
static bool loaded;

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
    return s;
}

/* the next word of *s, cut off (NULL: none) */
static char *word(char **s) {
    char *p = *s;
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) return NULL;
    char *w = p;
    while (*p && *p != ' ' && *p != '\t') p++;
    if (*p) *p++ = 0;
    *s = p;
    return w;
}

static void set(lang_t *l, const char *k, char *v) {
    if (!strcasecmp(k, "name")) l->name = v;
    else if (!strcasecmp(k, "elf")) l->elf = v;
    else if (!strcasecmp(k, "ext")) l->ext = v;
    else if (!strcasecmp(k, "stack")) l->stack_kb = (unsigned)atoi(v);
    else if (!strcasecmp(k, "repl")) l->repl = !strcasecmp(v, "yes") || !strcmp(v, "1");
    else if (!strcasecmp(k, "output")) l->to_c = !strcasecmp(v, "c");
    else if (!strcasecmp(k, "build")) l->gcc = !strcasecmp(v, "gcc");
    else if (!strcasecmp(k, "cflags")) l->cflags = v;
    else if (!strcasecmp(k, "case")) l->nocase = !strcasecmp(v, "no") || !strcmp(v, "0");
    else if (!strcasecmp(k, "strings")) l->quotes = v;
    else if (!strcasecmp(k, "comment")) {
        for (int i = 0; i < 2; i++) l->line[i] = word(&v);
    } else if (!strcasecmp(k, "block")) {
        for (int i = 0; i < 2; i++) {
            l->bopen[i] = word(&v);
            l->bclose[i] = l->bopen[i] ? word(&v) : NULL;
            if (!l->bclose[i]) l->bopen[i] = NULL;
        }
    } else if (!strcasecmp(k, "keywords")) {
        char *w;
        while ((w = word(&v)) != NULL && l->nkw < LANG_KW_MAX) l->kw[l->nkw++] = w;
    }
}

static void parse(void) {
    nlang = 0;
    lang_t *l = NULL;
    for (char *p = text; p && *p;) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        char *s = trim(p);
        p = nl ? nl + 1 : NULL;
        if (!*s || *s == ';' || *s == '#') continue;
        if (*s == '[') {
            char *e = strchr(s, ']');
            if (!e || nlang == LANG_MAX) {
                l = NULL;
                continue;
            }
            *e = 0;
            l = &langs[nlang++];
            memset(l, 0, sizeof *l);
            l->id = trim(s + 1);
            l->name = l->id;
            l->stack_kb = 64;
            continue;
        }
        char *eq = strchr(s, '=');
        if (!l || !eq) continue;
        *eq = 0;
        set(l, trim(s), trim(eq + 1));
    }
    for (int i = 0; i < nlang; i++)
        if (!langs[i].ext) langs[i].ext = "";
}

/* the file again if it changed (or went); looked at once in 2 s at most (the
 * commander asks for every name it draws) */
static void load(void) {
    static uint64_t last;
    const uint64_t now = time_us_64();
    if (last && now - last < 2000000) return;
    last = now;
    FILINFO fi;
    if (f_stat(LANG_INI, &fi) != FR_OK) {
        nlang = 0;
        loaded = false;
        return;
    }
    if (loaded && fi.fdate == ini_date && fi.ftime == ini_time && fi.fsize == ini_size) return;
    if (!langs && !(langs = frank_psram_malloc(sizeof(lang_t) * LANG_MAX))) return;
    FIL f;
    if (fi.fsize > 64 * 1024 || f_open(&f, LANG_INI, FA_READ) != FR_OK) return;
    char *t = frank_psram_malloc((size_t)fi.fsize + 1);
    UINT n = 0;
    if (t && f_read(&f, t, (UINT)fi.fsize, &n) == FR_OK) {
        t[n] = 0;
        free(text);
        text = t;
        parse();
        ini_date = fi.fdate, ini_time = fi.ftime, ini_size = fi.fsize;
        loaded = true;
    } else {
        free(t);
    }
    f_close(&f);
}

int lang_count(void) {
    load();
    return nlang;
}

const lang_t *lang_get(int i) { return i >= 0 && i < nlang ? &langs[i] : NULL; }

int lang_index(const lang_t *l) { return l ? (int)(l - langs) : -1; }

const lang_t *lang_by_path(const char *path) {
    const char *d = strrchr(path, '.');
    if (!d || strchr(d, '/')) return NULL;
    const size_t n = strlen(d);
    load();
    for (int i = 0; i < nlang; i++) {
        /* ".py .pyw": a whole word of the list */
        char ext[256];
        snprintf(ext, sizeof ext, "%s", langs[i].ext);
        char *s = ext, *w;
        while ((w = word(&s)) != NULL)
            if (strlen(w) == n && !strcasecmp(w, d)) return &langs[i];
    }
    return NULL;
}

const lang_t *lang_by_cmd(const char *cmd) {
    load();
    for (int i = 0; i < nlang; i++)
        if (!strcasecmp(langs[i].id, cmd)) return &langs[i];
    return NULL;
}

const char *lang_last_error(void) { return prog_error_at(); }

static void full_path(const char *name, char *out) {
    if (name[0] == '/' || strchr(name, ':')) strncpy(out, name, FSX_PATH - 1), out[FSX_PATH - 1] = 0;
    else fsx_join(LANG_DIR, name, out);
}

static bool present(const lang_t *l, const char *elf, const char *path) {
    if (fsx_exists(path)) return true;
    term_printf("%s: %s is not on the card (tools/card.sh puts the languages in " LANG_DIR ")\n", l->id, elf);
    return false;
}

int lang_run(const lang_t *l, const char *cwd, int argc, char **argv) {
    char elf[FSX_PATH];
    prog_error_clear();
    if (l->gcc && argc > 0) {
        /* the firmware's gcc (fkas for assembly) makes an .elf, which runs */
        char out[FSX_PATH], name[64];
        snprintf(name, sizeof name, "%s", fsx_name(argv[0]));
        char *dot = strrchr(name, '.');
        if (dot) *dot = 0;
        f_mkdir(LANG_DIR "/out");
        snprintf(out, sizeof out, LANG_DIR "/out/%s.elf", name);
        char *g[] = {"gcc", "-o", out, argv[0], NULL};
        const int r = cc_gcc(cwd, 4, g);
        if (r) return r;
        char *v[32];
        int n = 0;
        v[n++] = out;
        for (int i = 1; i < argc && n < 31; i++) v[n++] = argv[i];
        v[n] = NULL;
        return cc_run(cwd, n, v);
    }
    if (!l->elf) {
        term_printf("%s: no elf in " LANG_INI "\n", l->id);
        return -1;
    }
    full_path(l->elf, elf);
    if (!present(l, l->elf, elf)) return -1;
    char *v[32];
    int n = 0;
    if (l->to_c && argc > 0) {
        /* a translator: the C it writes, run by TinyCC (Pascal: p2c) */
        char out[FSX_PATH], name[64];
        snprintf(name, sizeof name, "%s", fsx_name(argv[0]));
        char *dot = strrchr(name, '.');
        if (dot) *dot = 0;
        f_mkdir(LANG_DIR "/out");
        snprintf(out, sizeof out, LANG_DIR "/out/%s.c", name);
        char *t[] = {elf, argv[0], out, NULL};
        const int r = l->stack_kb > 64 ? cc_run_stack(cwd, 3, t, l->stack_kb * 1024u) : cc_run(cwd, 3, t);
        if (r) return r;
        static char flags[256];
        snprintf(flags, sizeof flags, "%s", l->cflags ? l->cflags : "");
        v[n++] = "tcc";
        char *s = flags, *w;
        while ((w = word(&s)) != NULL && n < 20) v[n++] = w;
        v[n++] = out;
        v[n++] = "-run";
        v[n++] = "@";
        for (int i = 1; i < argc && n < 31; i++) v[n++] = argv[i];
        v[n] = NULL;
        return cc_tcc(cwd, n, v);
    }
    v[n++] = elf;
    for (int i = 0; i < argc && n < 31; i++) v[n++] = argv[i];
    v[n] = NULL;
    return l->stack_kb > 64 ? cc_run_stack(cwd, n, v, l->stack_kb * 1024u) : cc_run(cwd, n, v);
}
