/*
 * frank-dev's host unit tests: the editor's document (src/ide/doc.c), the
 * highlighter (src/ide/hl.c), the UTF-8 helpers (src/util/text.c), the
 * settings file (src/sys/settings.c) and the paths (src/fs/fsx.c), built for
 * the desktop and run there:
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
#include "fs/fsx.h"
#include "ide/doc.h"
#include "ide/hl.h"
#include "sys/settings.h"
#include "util/text.h"
#include "lang/lang.h"

/* hl.c asks for the languages on the card (src/lang/lang.c): none in the tests */
const lang_t *lang_by_path(const char *path) {
    (void)path;
    return NULL;
}
int lang_index(const lang_t *l) {
    (void)l;
    return -1;
}
const lang_t *lang_get(int i) {
    (void)i;
    return NULL;
}

/* what the units take from the firmware */
void *frank_psram_malloc(size_t n) { return malloc(n); }
void *frank_sram_malloc(size_t n) { return malloc(n); }
void frank_crumb(uint32_t stage, uint32_t arg) { (void)stage, (void)arg; }
void sys_poll(void) {}
static bool usb_mounted;        /* the stick, as the tests want it */
bool frank_usb_disk_mounted(void) { return usb_mounted; }
int frank_usb_disk_poll(void) { return 0; }
void frank_usb_disk_eject(void) { usb_mounted = false; }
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

static void test_fsx(void) {
    char p[FSX_PATH], d[FSX_PATH + 4];
    /* joining: relative, absolute, "." and "..", both slashes */
    fsx_join("/", "src", p);
    CHECK(!strcmp(p, "/src"));
    fsx_join("/src", "games/../tools/./x.c", p);
    CHECK(!strcmp(p, "/src/tools/x.c"));
    fsx_join("/src", "\\a\\b", p);
    CHECK(!strcmp(p, "/a/b"));
    fsx_join("/src", "..", p);
    CHECK(!strcmp(p, "/"));
    fsx_join("/", "..", p);
    CHECK(!strcmp(p, "/"));
    fsx_join("/src", "", p);
    CHECK(!strcmp(p, "/src"));
    /* drives: C: is the card, D: the stick (FatFs volume 1), as the user types
     * them and as they come back */
    fsx_join("/src", "C:\\x", p);
    CHECK(!strcmp(p, "/x"));
    fsx_join("/src", "c:x", p);
    CHECK(!strcmp(p, "/x"));
    fsx_join("/src", "D:\\x\\y", p);
    CHECK(!strcmp(p, "1:/x/y"));
    fsx_join("/src", "d:", p);
    CHECK(!strcmp(p, "1:/"));
    fsx_join("1:/x", "y", p);
    CHECK(!strcmp(p, "1:/x/y"));
    fsx_join("1:/x", "/z", p);                  /* absolute on the same drive */
    CHECK(!strcmp(p, "1:/z"));
    fsx_join("1:/x", "..", p);
    CHECK(!strcmp(p, "1:/"));
    fsx_join("1:/", "..", p);
    CHECK(!strcmp(p, "1:/"));
    fsx_join("1:/x", "1:/q", p);
    CHECK(!strcmp(p, "1:/q"));
    fsx_join("1:/x", "c:", p);
    CHECK(!strcmp(p, "/"));
    fsx_join("/", "Z:\\x", p);                  /* no such drive: the card */
    CHECK(!strcmp(p, "/x"));
    CHECK(fsx_drive("/x") == 0 && fsx_drive("1:/x") == 1 && fsx_drive("1:/") == 1);
    CHECK(fsx_is_root("/") && fsx_is_root("1:/") && !fsx_is_root("/x") && !fsx_is_root("1:/x"));
    CHECK(!strcmp(fsx_root(0), "/") && !strcmp(fsx_root(1), "1:/"));
    CHECK(fsx_letter(0) == 'C' && fsx_letter(1) == 'D');
    /* shown DOS-style */
    fsx_display("/", d, sizeof d);
    CHECK(!strcmp(d, "C:\\"));
    fsx_display("/src/x.c", d, sizeof d);
    CHECK(!strcmp(d, "C:\\src\\x.c"));
    fsx_display("1:/", d, sizeof d);
    CHECK(!strcmp(d, "D:\\"));
    fsx_display("1:/a/b", d, sizeof d);
    CHECK(!strcmp(d, "D:\\a\\b"));
    /* names and parents */
    CHECK(!strcmp(fsx_name("/src/x.c"), "x.c") && !strcmp(fsx_name("1:/x"), "x") && !strcmp(fsx_name("1:/"), ""));
    strcpy(p, "/src/x.c"), fsx_parent(p);
    CHECK(!strcmp(p, "/src"));
    strcpy(p, "/src"), fsx_parent(p);
    CHECK(!strcmp(p, "/"));
    strcpy(p, "1:/src/x"), fsx_parent(p);
    CHECK(!strcmp(p, "1:/src"));
    strcpy(p, "1:/src"), fsx_parent(p);
    CHECK(!strcmp(p, "1:/"));
    strcpy(p, "1:/"), fsx_parent(p);
    CHECK(!strcmp(p, "1:/"));
    /* a root exists when its drive is there */
    CHECK(fsx_is_dir("/") && fsx_exists("/"));
    usb_mounted = false;
    CHECK(!fsx_is_dir("1:/") && !fsx_exists("1:/") && !fsx_drive_ready(1));
    usb_mounted = true;
    CHECK(fsx_is_dir("1:/") && fsx_drive_ready(1));
    usb_mounted = false;
    /* a listing: ".." everywhere but at a root */
    f_mkdir("/lst");
    put_file("/lst/a.txt", "a");
    fsx_list_t l = {0};
    CHECK(fsx_list_read(&l, "/lst", false) == FR_OK && l.n == 2 && !strcmp(l.e[0].name, ".."));
    fsx_list_sort(&l, FSX_BY_NAME);
    CHECK(!strcmp(l.e[1].name, "a.txt") && l.e[1].size == 1);
    CHECK(fsx_list_read(&l, "/", false) == FR_OK && l.n >= 1 && strcmp(l.e[0].name, ".."));
    fsx_list_free(&l);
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
    test_fsx();
    printf("%d checks, %d failed\n", checks, fails);
    char cmd[64];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd)) {}
    return fails ? 1 : 0;
}
