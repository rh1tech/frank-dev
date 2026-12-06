/*
 * frank-dev's host unit tests: the editor's document (src/ide/doc.c), the
 * highlighter (src/ide/hl.c), the UTF-8 helpers (src/util/text.c) and the
 * settings file (src/sys/settings.c), built for the desktop and run there:
 *
 *   cmake -S host -B build-host && cmake --build build-host && build-host/frank_dev_tests
 *
 * Files go through frank-sdk's host FatFs (a directory, made fresh).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ff.h"
#include "ide/doc.h"
#include "ide/hl.h"
#include "sys/settings.h"
#include "util/text.h"

/* what the units take from the firmware */
void *frank_psram_malloc(size_t n) { return malloc(n); }
void sys_poll(void) {}
extern const char *host_sd_root;

static int fails, checks;
#define CHECK(c)                                                                  \
    do {                                                                          \
        checks++;                                                                 \
        if (!(c)) fails++, printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);    \
    } while (0)

static char *all(const doc_t *d) {
    int n;
    return doc_text(d, (pos_t){0, 0}, (pos_t){d->n - 1, doc_len(d, d->n - 1)}, &n);
}

static void put_file(const char *path, const char *text) {
    FIL f;
    UINT w;
    f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS);
    f_write(&f, text, (UINT)strlen(text), &w);
    f_close(&f);
}

static char *get_file(const char *path) {
    static char b[4096];
    FIL f;
    UINT r = 0;
    b[0] = 0;
    if (f_open(&f, path, FA_READ) == FR_OK) f_read(&f, b, sizeof b - 1, &r), f_close(&f);
    b[r] = 0;
    return b;
}

static void test_doc(void) {
    doc_t *d = doc_new();
    CHECK(d && d->n == 1 && doc_len(d, 0) == 0);
    pos_t e = doc_insert(d, (pos_t){0, 0}, "hello\nworld", 11, true);
    CHECK(d->n == 2 && e.line == 1 && e.col == 5);
    CHECK(!strcmp(doc_line(d, 0), "hello") && !strcmp(doc_line(d, 1), "world"));
    char *t = all(d);
    CHECK(!strcmp(t, "hello\nworld"));
    free(t);
    /* a delete across the line break joins the lines */
    doc_delete(d, (pos_t){0, 3}, (pos_t){1, 2}, false);
    CHECK(d->n == 1 && !strcmp(doc_line(d, 0), "helrld"));
    /* undo and redo, one group each */
    pos_t at;
    CHECK(doc_undo(d, &at));
    t = all(d);
    CHECK(!strcmp(t, "hello\nworld"));
    free(t);
    CHECK(doc_redo(d, &at));
    CHECK(!strcmp(doc_line(d, 0), "helrld"));
    /* typing joins one undo group */
    doc_break(d);
    pos_t p = {0, 6};
    for (const char *c = "abc"; *c; c++) p = doc_insert(d, p, c, 1, true);
    CHECK(!strcmp(doc_line(d, 0), "helrldabc"));
    CHECK(doc_undo(d, &at) && !strcmp(doc_line(d, 0), "helrld"));
    /* positions over UTF-8 */
    doc_delete(d, (pos_t){0, 0}, (pos_t){0, doc_len(d, 0)}, false);
    doc_insert(d, (pos_t){0, 0}, "aПb", 4, false);
    CHECK(doc_right(d, (pos_t){0, 1}).col == 3);
    CHECK(doc_left(d, (pos_t){0, 3}).col == 1);
    /* tabs and visual columns */
    doc_delete(d, (pos_t){0, 0}, (pos_t){0, doc_len(d, 0)}, false);
    doc_insert(d, (pos_t){0, 0}, "\tx", 2, false);
    CHECK(doc_vcol(d, 0, 1, 4) == 4 && doc_col_at(d, 0, 4, 4) == 1);
    doc_free(d);
}

static void test_doc_files(void) {
    put_file("/crlf.txt", "one\r\ntwo\r\n");
    doc_t *d = doc_new();
    CHECK(doc_load(d, "/crlf.txt"));
    CHECK(d->crlf && d->n == 3 && !strcmp(doc_line(d, 1), "two") && doc_len(d, 2) == 0);
    CHECK(!doc_changed_on_disk(d));
    doc_insert(d, (pos_t){0, 3}, "!", 1, false);
    CHECK(d->modified);
    CHECK(doc_save(d, "/crlf.txt") && !d->modified);
    CHECK(!strcmp(get_file("/crlf.txt"), "one!\r\ntwo\r\n"));
    /* a long line, and one with no end of line */
    char big[3000];
    memset(big, 'x', sizeof big - 1);
    big[sizeof big - 1] = 0;
    put_file("/long.txt", big);
    CHECK(doc_load(d, "/long.txt") && d->n == 1 && doc_len(d, 0) == (int)sizeof big - 1);
    sleep(2);                                   /* FAT times have 2 s steps */
    put_file("/long.txt", "changed");
    CHECK(doc_changed_on_disk(d));
    doc_free(d);
}

static void classes(hl_lang_t lang, const char *s, uint8_t st, uint8_t *cls, uint8_t *out_st) {
    *out_st = hl_line(lang, s, (int)strlen(s), st, cls);
}

static void test_hl(void) {
    CHECK(hl_lang_of("/a/b.c") == LANG_C && hl_lang_of("x.lua") == LANG_LUA && hl_lang_of("x.txt") == LANG_NONE);
    uint8_t cls[128], st;
    classes(LANG_C, "int x = 42; /* c", 0, cls, &st);
    CHECK(cls[0] == HL_TYPE && cls[4] == HL_TEXT && cls[8] == HL_NUMBER && cls[12] == HL_COMMENT);
    CHECK(st != 0);                             /* inside a block comment */
    classes(LANG_C, "still */ return", st, cls, &st);
    CHECK(cls[0] == HL_COMMENT && cls[9] == HL_KEYWORD && st == 0);
    classes(LANG_C, "#include <stdio.h>", 0, cls, &st);
    CHECK(cls[0] == HL_PREPROC && cls[10] == HL_PREPROC);
    classes(LANG_C, "s = \"a\\\"b\"; // x", 0, cls, &st);
    CHECK(cls[4] == HL_STRING && cls[8] == HL_STRING && cls[13] == HL_COMMENT);
    classes(LANG_LUA, "local s = [[long", 0, cls, &st);
    CHECK(cls[0] == HL_KEYWORD && cls[10] == HL_STRING && st != 0);
    classes(LANG_LUA, "end]] -- c", st, cls, &st);
    CHECK(cls[0] == HL_STRING && cls[6] == HL_COMMENT && st == 0);
    CHECK(hl_scan(LANG_C, "/* a", 4, 0) == hl_line(LANG_C, "/* a", 4, 0, cls));
}

static void test_text(void) {
    char out[4];
    CHECK(utf8_put(0x41F, out) == 2 && (uint8_t)out[0] == 0xD0 && (uint8_t)out[1] == 0x9F);
    CHECK(utf8_put(0x20AC, out) == 3 && utf8_put(0x1F600, out) == 4);
    const char *s = "aПЄ€";
    CHECK(utf8_len(s) == 4 && utf8_offset(s, 2) == 3);
    const char *p = s;
    CHECK(utf8_next(&p) == 'a' && utf8_next(&p) == 0x41F && utf8_next(&p) == 0x404 && utf8_next(&p) == 0x20AC);
    const char bad[] = {(char)0xC3, 0};
    p = bad;
    CHECK(utf8_next(&p) == UTF8_BAD);
    char c[8];
    utf8_copy(c, sizeof c, "ПППП", 3);
    CHECK(!strcmp(c, "ППП"));
    CHECK(cp866_to_uni(0x80) == 0x410 && cp1251_to_uni(0xC0) == 0x410 && cp1251_to_uni(0x41) == 'A');
}

static void test_settings(void) {
    f_unlink(CONFIG_PATH);
    config_load();
    CHECK(cfg.res == 640 && cfg.tab == 4 && cfg.autoindent && cfg.volume == 80);
    cfg.res = 800, cfg.tab = 8, cfg.use_tabs = true, cfg.audio_out = 2, cfg.volume = 33;
    strcpy(cfg.wifi_ssid, "home net");
    strcpy(cfg.wifi_pass, "p=a;ss");
    CHECK(config_save());
    memset(&cfg, 0, sizeof cfg);
    config_load();
    CHECK(cfg.res == 800 && cfg.tab == 8 && cfg.use_tabs && cfg.audio_out == 2 && cfg.volume == 33);
    CHECK(!strcmp(cfg.wifi_ssid, "home net") && !strcmp(cfg.wifi_pass, "p=a;ss"));
    /* by hand: comments, spaces, unknown keys, bad values clamped */
    put_file(CONFIG_PATH, "; mine\n[editor]\n  tab =  99 \nwhatever = 1\n[screen]\nresolution=1024\n");
    config_load();
    CHECK(cfg.tab == 16 && cfg.res == 640);
}

int main(int argc, char **argv) {
    char dir[] = "/tmp/frankdev-tests-XXXXXX";
    host_sd_root = mkdtemp(dir);
    if (!host_sd_root) return 2;
    test_doc();
    test_doc_files();
    test_hl();
    test_text();
    test_settings();
    printf("%d checks, %d failed\n", checks, fails);
    char cmd[64];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd)) {}
    return fails ? 1 : 0;
}
