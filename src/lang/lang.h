/*
 * frank-dev — the languages on the card (/frankdev/lang/languages.ini): an
 * interpreter is a program (.elf) there, run with the script as its argument,
 * so a language is added without a new firmware.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>

#define LANG_DIR "/frankdev/lang"
#define LANG_INI LANG_DIR "/languages.ini"
#define LANG_MAX 32
#define LANG_KW_MAX 400

typedef struct {
    const char *id;         /* the section: the command (python, basic) */
    const char *name;       /* MicroPython 1.24 */
    const char *elf;        /* /frankdev/lang/micropython.elf */
    const char *ext;        /* ".py .pyw" */
    unsigned stack_kb;      /* > 64: a stack in PSRAM */
    bool repl;              /* the command alone starts it with no script */
    /* "output = c": the elf translates (SCRIPT OUT.c) and TinyCC runs the C
     * with cflags before it (Pascal: p2c) */
    bool to_c;
    bool gcc;               /* "build = gcc": the firmware's gcc makes the program (assembly) */
    const char *cflags;
    /* the IDE's highlighting */
    bool nocase;            /* keywords in any case (BASIC, Pascal) */
    const char *line[2];    /* line comments: "#", "--", "REM" (a word) */
    const char *bopen[2], *bclose[2];   /* block comments: "(*" "*)", "{" "}" */
    const char *quotes;     /* the string quotes: "\"'" */
    const char *kw[LANG_KW_MAX];
    int nkw;
} lang_t;

/* the languages (the file read again when its date changes) */
int lang_count(void);
const lang_t *lang_get(int i);
int lang_index(const lang_t *l);
/* by the file's extension, or by its command name; NULL: none */
const lang_t *lang_by_path(const char *path);
const lang_t *lang_by_cmd(const char *cmd);
/* the script (argv[0], with its args after) run as a program, from cwd;
 * argc 0: the interpreter alone (its prompt). The program's result, or -1
 * with the reason on the screen (no interpreter on the card). */
int lang_run(const lang_t *l, const char *cwd, int argc, char **argv);
/* "file:line: text" where the last run's script failed (fk_error_at), or "" */
const char *lang_last_error(void);
