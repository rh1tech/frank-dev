/*
 * frank-dev — the shell: the commands typed on the commander's command line.
 * Output goes to the terminal (the user screen behind the panels).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "frank/psram.h"
#include "cmdr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "api/prog.h"
#include "cc/cc.h"
#include "cc/gcc295.h"
#include "app/app.h"
#include "media/media.h"
#include "lang/lang.h"
#include "lua/lua_run.h"
#include "net/net.h"
#include "player/uf2.h"
#include "sys/settings.h"
#include "frank/platform.h"
#include "fs/fsx.h"
#include "pico/stdlib.h"
#include "kbd/kbd.h"
#include "sys/clock.h"
#include "sys/sys.h"
#include "term/term.h"
#include "util/text.h"
#include "video/vid.h"

#define MAXARG 16

static int split(char *s, char **argv) {
    int n = 0;
    while (*s && n < MAXARG) {
        while (*s == ' ') s++;
        if (!*s) break;
        if (*s == '"') {
            argv[n++] = ++s;
            while (*s && *s != '"') s++;
        } else {
            argv[n++] = s;
            while (*s && *s != ' ') s++;
        }
        if (*s) *s++ = 0;
    }
    return n;
}

static bool stop_requested(void) {
    sys_poll();
    kbd_key_t k;
    while (kbd_get(&k))
        if (k.code == KEY_ESC || (k.code == 'c' && (k.mods & KMOD_CTRL)) || k.code == KEY_BREAK) return true;
    return kbd_break();
}

static void err(const char *what, const char *path, FRESULT r) {
    char d[FSX_PATH + 4];
    fsx_display(path, d, sizeof d);
    term_printf("%s %s: %s\n", what, d, fsx_error(r));
}

/* ---- the commands ---- */

static void c_help(int argc, char **argv, char *cwd) {
    (void)argc, (void)argv, (void)cwd;
    term_puts("cd [dir]          the directory              dir [path]        list files\n"
              "c:, d:            the drive (D: a USB stick) umount            unmount the USB stick\n"
              "type file         show a text file           view file         the viewer (pictures, music too)\n"
              "copy src dst      copy files, directories    move src dst      move or rename\n"
              "del path...       delete (dirs with all)     md dir, rd dir    make, remove a directory\n"
              "cls               clear the screen           mem               memory\n"
              "date [Y-M-D]      the date                   time [h:m:s]      the time\n"
              "tz [+3|-5:30]     the time zone              ntp [on|off]      the clock from the internet\n"
              "mode 640|800      the screen                 ver               the version\n"
              "run file [args]   a .c .rsp .lua .elf .app   tcc ...           the C compiler's command line\n"
              "gcc [-O2] [-c] [-o x.elf] file...  gcc 2.95.3: .c, .s, .o into a program (run x.elf)\n"
              "uf2 file [-o x.uf2]  a .c, .rsp, .elf, .lua as a firmware of its own (run x.uf2)\n"
              "lua [file]        Lua: a script, or a prompt edit [file]       the IDE\n"
              "lang              the other languages on the card (python, basic...): NAME [file]\n"
              "net [scan|join|off|dns|get]  the network (net join SSID PASSWORD, net get URL [file])\n"
              "font [vga|terminus]  the screen's font\n"
              "play [file|pause|go|stop]  music in the background: MP3, FLAC, WAV, MOD\n"
              "restart, bootsel  restart the board\n");
}

static void c_cd(int argc, char **argv, char *cwd) {
    if (argc < 2) {
        char d[FSX_PATH + 4];
        fsx_display(cwd, d, sizeof d);
        term_printf("%s\n", d);
        return;
    }
    char np[FSX_PATH];
    fsx_join(cwd, argv[1], np);
    if (!fsx_is_dir(np)) {
        err("No such directory", np, FR_NO_PATH);
        return;
    }
    strcpy(cwd, np);
    sh_cwd_changed = true;
}

static void c_dir(int argc, char **argv, char *cwd) {
    char path[FSX_PATH];
    fsx_join(cwd, argc > 1 ? argv[1] : ".", path);
    fsx_list_t l = {0};
    const FRESULT r = fsx_list_read(&l, path, false);
    if (r != FR_OK) {
        err("Cannot list", path, r);
        fsx_list_free(&l);
        return;
    }
    fsx_list_sort(&l, FSX_BY_NAME);
    char d[FSX_PATH + 4];
    fsx_display(path, d, sizeof d);
    term_printf(" Directory of %s\n\n", d);
    uint64_t total = 0;
    int files = 0, dirs = 0;
    const int nw = vid_cols() - 40;
    for (int i = 0; i < l.n; i++) {
        const fsx_entry_t *e = &l.e[i];
        char line[FSX_PATH + 64], name[FSX_PATH];
        utf8_copy(name, sizeof name, e->name, nw);
        const int pad = nw - utf8_len(name);
        if (e->attr & AM_DIR) {
            snprintf(line, sizeof line, "%s%*s     <DIR>   ", name, pad > 0 ? pad : 0, "");
            dirs++;
        } else {
            snprintf(line, sizeof line, "%s%*s %13lu ", name, pad > 0 ? pad : 0, "", (unsigned long)e->size);
            files++, total += e->size;
        }
        term_puts(line);
        if (e->date)
            term_printf(" %02u.%02u.%04u %02u:%02u", e->date & 31, (e->date >> 5) & 15, (e->date >> 9) + 1980,
                        e->time >> 11, (e->time >> 5) & 63);
        term_putc('\n');
        if (stop_requested()) break;
    }
    FATFS *fs = NULL;
    DWORD fre = 0;
    if (f_getfree(fsx_root(fsx_drive(path)), &fre, &fs) != FR_OK || !fs) fre = 0;
    term_printf("%9d file(s) %14llu bytes\n%9d dir(s)  %14llu bytes free\n", files, (unsigned long long)total, dirs,
                fs ? (unsigned long long)fre * fs->csize * 512 : 0ull);
    fsx_list_free(&l);
}

static void c_type(int argc, char **argv, char *cwd) {
    if (argc < 2) return term_puts("type FILE\n");
    char path[FSX_PATH];
    fsx_join(cwd, argv[1], path);
    FIL f;
    FRESULT r = f_open(&f, path, FA_READ);
    if (r != FR_OK) return err("Cannot open", path, r);
    static char buf[1024];
    char carry[4];
    int nc = 0;
    UINT n;
    while (f_read(&f, buf + nc, sizeof buf - 1 - (UINT)nc, &n) == FR_OK && n) {
        memcpy(buf, carry, (size_t)nc);
        int len = nc + (int)n;
        /* keep a code point cut at the end of the block for the next one */
        int cut = len;
        while (cut > 0 && cut > len - 4 && ((uint8_t)buf[cut - 1] & 0xC0) == 0x80) cut--;
        if (cut > 0 && (uint8_t)buf[cut - 1] >= 0xC0) cut--;
        else cut = len;
        nc = len - cut;
        memcpy(carry, buf + cut, (size_t)nc);
        buf[cut] = 0;
        term_puts(buf);
        if (stop_requested()) break;
    }
    f_close(&f);
    term_putc('\n');
}

static bool sh_progress(void *c, const char *src, uint64_t done, uint64_t size) {
    (void)c, (void)src, (void)done, (void)size;
    return !stop_requested();
}

static void c_copy(int argc, char **argv, char *cwd, bool move) {
    if (argc < 3) return term_printf("%s SRC DST\n", move ? "move" : "copy");
    char s[FSX_PATH], d[FSX_PATH];
    fsx_join(cwd, argv[1], s);
    fsx_join(cwd, argv[2], d);
    if (fsx_is_dir(d)) {
        char t[FSX_PATH];
        fsx_join(d, fsx_name(s), t);
        strcpy(d, t);
    }
    fsx_op_t op = {.progress = sh_progress, .overwrite_all = true};
    const FRESULT r = move ? fsx_move(&op, s, d) : fsx_copy(&op, s, d);
    if (r != FR_OK) return err(move ? "Cannot move" : "Cannot copy", s, r);
    term_printf("%lu file(s), %llu bytes\n", (unsigned long)op.files, (unsigned long long)op.bytes);
}

static void c_del(int argc, char **argv, char *cwd) {
    if (argc < 2) return term_puts("del PATH...\n");
    for (int i = 1; i < argc; i++) {
        char p[FSX_PATH];
        fsx_join(cwd, argv[i], p);
        fsx_op_t op = {.progress = sh_progress};
        const FRESULT r = fsx_delete(&op, p);
        if (r != FR_OK) err("Cannot delete", p, r);
    }
}

static void c_md(int argc, char **argv, char *cwd) {
    if (argc < 2) return term_puts("md DIR\n");
    char p[FSX_PATH];
    fsx_join(cwd, argv[1], p);
    const FRESULT r = f_mkdir(p);
    if (r != FR_OK) err("Cannot create", p, r);
}

static void c_rd(int argc, char **argv, char *cwd) {
    if (argc < 2) return term_puts("rd DIR\n");
    char p[FSX_PATH];
    fsx_join(cwd, argv[1], p);
    const FRESULT r = f_unlink(p);
    if (r != FR_OK) err("Cannot remove (is it empty?)", p, r);
}

static void c_mem(int argc, char **argv, char *cwd) {
    (void)argc, (void)argv, (void)cwd;
    term_printf("SRAM free %u KB, PSRAM %u KB\n", (unsigned)(frank_sram_free() / 1024), (unsigned)(frank_psram_size() / 1024));
    frank_heap_report();
}

static void c_ver(int argc, char **argv, char *cwd) {
    (void)argc, (void)argv, (void)cwd;
    term_printf("frank-dev %s, built " __DATE__ "\nScreen %dx%d cells, font Terminus 8x16 (%d glyphs)\n", FW_VERSION, vid_cols(),
                vid_rows(), vid_glyph_count());
}

/* "tz" the time zone, "tz +3" set (and kept in the settings) */
static void c_tz(int argc, char **argv) {
    char t[12];
    if (argc > 1) {
        cfg.tz_min = tz_parse(argv[1]);
        config_save();
    }
    tz_text(cfg.tz_min, t);
    term_printf("time zone UTC%s; the clock from the internet at boot: %s\n", t, cfg.ntp_boot ? "yes" : "no");
}

/* "ntp" the clock from the internet now, "ntp on|off" at every boot too */
static void c_ntp(int argc, char **argv) {
    if (argc > 1 && (!strcmp(argv[1], "on") || !strcmp(argv[1], "off"))) {
        cfg.ntp_boot = !strcmp(argv[1], "on");
        config_save();
        return c_tz(1, argv);
    }
    if (net_time_sync()) return term_printf("ntp: %s\n", net_error());
    frank_rtc_time_t t;
    char z[12];
    tz_text(cfg.tz_min, z);
    if (clock_now(&t))
        term_printf("%04d-%02d-%02d %02d:%02d:%02d (UTC%s)\n", t.year, t.mon, t.day, t.hour, t.min, t.sec, z);
}

static void c_date(int argc, char **argv, char *cwd, bool is_time) {
    (void)cwd;
    frank_rtc_time_t t;
    const bool ok = clock_now(&t);
    if (argc > 1) {
        unsigned a, b, c = 0;
        const int n = sscanf(argv[1], is_time ? "%u:%u:%u" : "%u-%u-%u", &a, &b, &c);
        if (n < (is_time ? 2 : 3)) return term_puts(is_time ? "time hh:mm[:ss]\n" : "date YYYY-MM-DD\n");
        if (!ok) t = (frank_rtc_time_t){2026, 1, 1, 0, 0, 0};
        if (is_time) t.hour = (uint8_t)a, t.min = (uint8_t)b, t.sec = (uint8_t)c;
        else t.year = (uint16_t)a, t.mon = (uint8_t)b, t.day = (uint8_t)c;
        if (!clock_set(&t)) return term_puts("The clock did not take it (no clock, or not a real date)\n");
    } else if (!ok) {
        return term_printf("The clock (%s) is not set: date YYYY-MM-DD, time hh:mm\n", clock_chip());
    }
    clock_now(&t);
    term_printf("%04u-%02u-%02u %02u:%02u:%02u\n", t.year, t.mon, t.day, t.hour, t.min, t.sec);
}

static void c_mode(int argc, char **argv, char *cwd) {
    (void)cwd;
    if (argc < 2) return term_printf("%s\n", vid_res() == VID_800x600 ? "800x600" : "640x480");
    sys_request_res(atoi(argv[1]) == 800 ? VID_800x600 : VID_640x480);
}

/* "play x.mp3" in the background, "play" what plays, "play pause|go|stop" */
static void c_play(int argc, char **argv, char *cwd) {
    char st[FSX_PATH + 32];
    if (argc < 2) {
        music_status(st, sizeof st);
        return term_printf("%s\n", st[0] ? st : "nothing plays (play FILE: MP3, FLAC, WAV, MOD)");
    }
    if (!strcmp(argv[1], "stop")) return music_stop();
    if (!strcmp(argv[1], "pause")) return music_pause(true);
    if (!strcmp(argv[1], "go")) return music_pause(false);
    char p[FSX_PATH];
    fsx_join(cwd, argv[1], p);
    if (!music_is(p) || music_play(p)) return term_printf("%s: cannot be played\n", argv[1]);
    music_status(st, sizeof st);
    term_printf("%s\n", st);
}

static void c_view(int argc, char **argv, char *cwd) {
    if (argc < 2) return term_puts("view FILE\n");
    char p[FSX_PATH];
    fsx_join(cwd, argv[1], p);
    if (image_is(p)) image_view(p);
    else if (music_is(p)) music_view(p);
    else cmdr_view(p);
}

/* after a program: what it returned and took, until a key (its output stays) */
static void after_run(const char *what, int r, uint32_t us) {
    term_attr(0x08);
    term_printf("\n[%s: %d, %lu.%03lu s, %u KB]  press a key", what, r, (unsigned long)(us / 1000000),
                (unsigned long)(us / 1000 % 1000), cc_last_peak() / 1024);
    term_attr(0x07);
    kbd_key_t k;
    while (kbd_get(&k)) {}       /* the keys the program left (its Ctrl+C) are not the answer */
    kbd_break();
    sys_key(&k, -1);
    term_putc('\n');
}

static void c_run(int argc, char **argv, char *cwd) {
    if (argc < 2) return term_puts("run FILE [args]: a C source, a project (.rsp), a Lua script, an object\n");
    char path[FSX_PATH];
    fsx_join(cwd, argv[1], path);
    if (!fsx_exists(path)) return err("No such file", path, FR_NO_FILE);
    /* a C source is compiled; an object (TinyCC's -o, or gcc's -c and ld -r on a PC) is linked:
     * TinyCC does both, binding the program to the firmware by name */
    const char *d = strrchr(argv[1], '.');
    if (d && !strcasecmp(d, ".uf2")) return cmdr_launch_uf2(path);   /* a firmware: launched */
    if (d && !strcasecmp(d, ".app")) {          /* a PicoMite program (app/app.h) */
        argv[1] = path;
        const uint32_t t0 = time_us_32();
        const int r = app_run(cwd, argc - 1, argv + 1);
        return after_run("exit", r, time_us_32() - t0);
    }
    if (d && !strcasecmp(d, ".lua")) {          /* a Lua script */
        argv[1] = path;
        const uint32_t t0 = time_us_32();
        const int r = lua_run(cwd, argc - 1, argv + 1);
        return after_run("exit", r, time_us_32() - t0);
    }
    if (d && !strcasecmp(d, ".rsp")) {          /* a project: its sources, compiled together */
        const uint32_t t0 = time_us_32();
        char dir[FSX_PATH];
        strcpy(dir, path);
        fsx_parent(dir);
        const int r = cc_run_project(dir, path, argc - 2, argv + 2);
        return after_run("exit", r, time_us_32() - t0);
    }
    const lang_t *lg = lang_by_path(argv[1]);
    if (lg && (!d || (strcasecmp(d, ".c") && strcasecmp(d, ".elf") && strcasecmp(d, ".o")))) {
        argv[1] = path;                         /* a language on the card (lang/lang.h) */
        const uint32_t t0 = time_us_32();
        const int r = lang_run(lg, cwd, argc - 1, argv + 1);
        return after_run("exit", r, time_us_32() - t0);
    }
    if (!d || (strcasecmp(d, ".c") && strcasecmp(d, ".elf") && strcasecmp(d, ".o")))
        return term_printf("%s: run takes a C source (.c), a project (.rsp), a Lua script (.lua), an object (.elf, .o), a PicoMite program (.app) or a firmware (.uf2)\n", argv[1]);
    argv[1] = path;
    const uint32_t t0 = time_us_32();
    const int r = cc_run(cwd, argc - 1, argv + 1);
    after_run("exit", r, time_us_32() - t0);
}

/* "lang": the languages on the card; "python [file]": one of them */
static void c_lang(void) {
    const int n = lang_count();
    if (!n) return term_puts("No languages: " LANG_INI " is not on the card (tools/card.sh)\n");
    for (int i = 0; i < n; i++) {
        const lang_t *l = lang_get(i);
        char elf[FSX_PATH];
        if (l->elf && l->elf[0] != '/') fsx_join(LANG_DIR, l->elf, elf);
        else snprintf(elf, sizeof elf, "%s", l->elf ? l->elf : "");
        /* (build = gcc has no interpreter: the firmware's gcc) */
        const bool here = l->gcc || fsx_exists(elf);
        term_printf("%-10s %-28s %-14s%s\n", l->id, l->name, l->ext, here ? "" : "  (not on the card)");
    }
}

static void c_lang_run(const lang_t *l, int argc, char **argv, char *cwd) {
    if (argc > 1) {
        char path[FSX_PATH];
        fsx_join(cwd, argv[1], path);
        if (!fsx_exists(path)) return err("No such file", path, FR_NO_FILE);
        argv[1] = path;
    } else if (!l->repl) {
        return term_printf("%s FILE [args]: %s\n", l->id, l->name);
    }
    const uint32_t t0 = time_us_32();
    const int r = lang_run(l, cwd, argc - 1, argv + 1);
    after_run(l->id, r, time_us_32() - t0);
}

static void c_tcc(int argc, char **argv, char *cwd) {
    argv[0] = "tcc";
    const uint32_t t0 = time_us_32();
    const int r = cc_tcc(cwd, argc, argv);
    if (r) term_printf("tcc: %d\n", r);
    (void)t0;
}

/* "uf2 x.c [-o y.uf2]": the program as a firmware of its own (src/player) */
static void uf2_progress(uint32_t done, uint32_t total, void *ctx) {
    (void)ctx;
    static unsigned last = ~0u;
    const unsigned pc = total ? (unsigned)((uint64_t)done * 100 / total) : 0;
    if (pc == last && done) return;
    last = pc;
    term_printf("\ruf2: writing %u%%", pc);
}

/* the boards a firmware can be made for (uf2 -l), and a -b's: "M1", "M1-vga" */
static void uf2_list(void) {
    static uf2_board_t b[24];
    const int n = uf2_boards(b, 24);
    term_puts("uf2: boards (-b), their output, the clocks they run at (MHz: CPU, PSRAM, flash):\n");
    for (int i = 0; i < n; i++)
        term_printf("  %-11s %-15s %3u %3u %3u  %s\n", i ? b[i].id : b[i].board, b[i].video_name, b[i].cpu_mhz,
                    b[i].psram_mhz, b[i].flash_mhz, b[i].name);
    if (n == 1) term_puts("  (no other boards' players in " UF2_PLAYERS_DIR ": tools/players.sh makes them)\n");
}
static bool uf2_pick(const char *want, uf2_target_t *t) {
    static uf2_board_t b[24];
    const int n = uf2_boards(b, 24);
    for (int i = 0; i < n; i++) {
        const bool own = !i && !strcasecmp(want, b[0].board);
        if (own || !strcasecmp(want, b[i].id) || (!strchr(want, '-') && !strcasecmp(want, b[i].board))) {
            snprintf(t->id, sizeof t->id, "%s", i ? b[i].id : "");
            return true;
        }
    }
    return false;
}

static void c_uf2(int argc, char **argv, char *cwd) {
    const char *src = NULL, *out = NULL;
    uf2_target_t t;
    memset(&t, 0, sizeof t);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-o") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "-l")) return uf2_list();
        else if (!strcmp(argv[i], "-b") && i + 1 < argc) {
            if (!uf2_pick(argv[++i], &t)) return term_printf("uf2: no players for %s (uf2 -l lists the boards)\n", argv[i]);
        } else if (!strcmp(argv[i], "-c") && i + 1 < argc) t.cpu_mhz = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "-p") && i + 1 < argc) t.psram_mhz = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "-f") && i + 1 < argc) t.flash_mhz = (unsigned)atoi(argv[++i]);
        else src = argv[i];
    }
    if (!src)
        return term_puts("uf2 file [-o out.uf2] [-b board[-video]] [-c cpu] [-p psram] [-f flash]: a .c, .rsp, .elf, .o\n"
                         "or .lua as a firmware of its own (run out.uf2), for this board or another (uf2 -l: the list);\n"
                         "the clocks in MHz: CPU 252, 378 or 504, PSRAM and flash at most so fast\n");
    if (t.cpu_mhz && t.cpu_mhz != 252 && t.cpu_mhz != 378 && t.cpu_mhz != 504)
        return term_puts("uf2: the CPU runs at 252, 378 or 504 MHz\n");
    char path[FSX_PATH], dst[FSX_PATH];
    fsx_join(cwd, src, path);
    if (!fsx_exists(path)) return err("No such file", path, FR_NO_FILE);
    if (out) {
        fsx_join(cwd, out, dst);
    } else {
        strcpy(dst, path);
        char *d = strrchr(dst, '.');
        if (d && d > strrchr(dst, '/')) *d = 0;
        if (t.id[0]) {   /* another board's: named after it, game-m1-vga.uf2 */
            char *e = dst + strlen(dst);
            snprintf(e, (size_t)(dst + sizeof dst - e), "-%s", t.id);
            for (; *e; e++)
                if (*e >= 'A' && *e <= 'Z') *e = (char)(*e - 'A' + 'a');
        }
        strcat(dst, ".uf2");
    }
    const uint32_t t0 = time_us_32();
    char info[200];
    const char *why = uf2_make(path, dst, &t, uf2_progress, NULL, info, sizeof info);
    if (why) return term_printf("\nuf2: %s\n", why);
    if (info[0]) term_printf("\ruf2: %s\n", info);
    FILINFO fi;
    char d[FSX_PATH + 4];
    fsx_display(dst, d, sizeof d);
    char then[96];
    if (t.id[0]) snprintf(then, sizeof then, "for %s: write it to that board (its BOOTSEL drive, or picotool)", t.id);
    else snprintf(then, sizeof then, "run %s to launch it", fsx_name(dst));
    term_printf("\ruf2: %s, %lu KB in %lu.%01lu s: %s\n", d, f_stat(dst, &fi) == FR_OK ? (unsigned long)(fi.fsize / 1024) : 0ul,
                (unsigned long)((time_us_32() - t0) / 1000000), (unsigned long)((time_us_32() - t0) / 100000 % 10), then);
}

static void c_gcc(int argc, char **argv, char *cwd) {
    argv[0] = "gcc";
    cc_gcc(cwd, argc, argv);
}

/* net [scan | join SSID PASSWORD | off | dns HOST | get URL [FILE]] */
static void c_net(int argc, char **argv, char *cwd) {
    const char *op = argc > 1 ? argv[1] : "";
    if (!*op) {
        net_status_t s;
        net_status(&s);
        term_printf("network: %s", net_state_text());
        if (s.version[0]) term_printf(" (%s)", s.version);
        if (s.wifi) term_printf("\n%s, %s, %d dBm", s.ssid, s.ip, s.rssi);
        term_putc('\n');
        return;
    }
    if (!strcmp(op, "scan")) {
        static char out[2048] FRANK_PSRAM_BSS;
        if (net_scan(out, sizeof out)) return term_printf("net: %s\n", net_error());
        term_puts("network                          dBm  enc  channel\n");
        for (char *l = strtok(out, "\n"); l; l = strtok(NULL, "\n")) {
            char *f[4] = {l, "", "", ""};
            for (int k = 1; k < 4; k++) {
                char *c = strrchr(l, ',');      /* the SSID may hold commas: fields from the right */
                if (!c) break;
                *c = 0;
                f[4 - k] = c + 1;
            }
            term_printf("%-32s %4s %4s %4s\n", f[0], f[1], f[2], f[3]);
        }
        return;
    }
    if (!strcmp(op, "join")) {
        if (argc < 3) return term_puts("net join SSID [PASSWORD]\n");
        term_printf("joining %s...\n", argv[2]);
        if (net_join(argv[2], argc > 3 ? argv[3] : "")) return term_printf("net: %s\n", net_error());
        net_status_t s;
        net_cached(&s);
        term_printf("online: %s\n", s.ip);
        snprintf(cfg.wifi_ssid, sizeof cfg.wifi_ssid, "%s", argv[2]);      /* joined at boot from now on */
        snprintf(cfg.wifi_pass, sizeof cfg.wifi_pass, "%s", argc > 3 ? argv[3] : "");
        config_save();
        return;
    }
    if (!strcmp(op, "off")) {
        net_quit();
        cfg.wifi_ssid[0] = cfg.wifi_pass[0] = 0;
        config_save();
        return term_puts("offline (and not joined at boot)\n");
    }
    if (!strcmp(op, "dns") && argc > 2) {
        char ip[16];
        if (net_resolve(argv[2], ip)) return term_printf("net: %s\n", net_error());
        return term_printf("%s: %s\n", argv[2], ip);
    }
    if (!strcmp(op, "get") && argc > 2) {
        const int cap = 256 * 1024;
        char *buf = frank_psram_malloc((size_t)cap);
        if (!buf) return term_puts("net: no memory\n");
        int status = 0;
        /* the programs' fk_http_get, by name: one HTTP client */
        typedef int (*get_fn)(const char *, void *, int, int *);
        const get_fn get = (get_fn)exports_lookup("fk_http_get");
        const int n = get ? get(argv[2], buf, cap, &status) : -1;
        if (n < 0) {
            term_printf("net: %s\n", net_error()[0] ? net_error() : "no reply");
        } else if (argc > 3) {
            char path[FSX_PATH];
            fsx_join(cwd, argv[3], path);
            FIL f;
            UINT w = 0;
            if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) f_write(&f, buf, (UINT)n, &w), f_close(&f);
            term_printf("HTTP %d: %d bytes to %s\n", status, (int)w, argv[3]);
        } else {
            term_printf("HTTP %d, %d bytes\n", status, n);
            const int show = n < 1500 ? n : 1500;
            for (int j = 0; j < show; j++) term_putc((uint8_t)buf[j] < 0x80 ? (uint8_t)buf[j] : '?');
            if (show < n) term_puts("\n...");
            term_putc('\n');
        }
        free(buf);
        return;
    }
    term_puts("net [scan | join SSID PASSWORD | off | dns HOST | get URL [FILE]]\n");
}

void sh_exec(const char *line, char *cwd) {
    char buf[1024];
    strncpy(buf, line, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    char *argv[MAXARG];
    const int argc = split(buf, argv);
    if (!argc) return;
    char *c = argv[0];
    for (char *p = c; *p; p++)
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p + 32);
    /* "c:", "d:" alone: the drive; "cd.." */
    if (c[0] >= 'a' && c[0] <= 'z' && c[1] == ':' && !c[2]) {
        if (c[0] - 'c' == fsx_drive(cwd)) return;          /* there already */
        char np[FSX_PATH];
        fsx_join(cwd, c, np);
        if (c[0] - 'c' < 0 || c[0] - 'c' >= FSX_DRIVES || !fsx_is_dir(np)) {
            term_printf("%c: is not ready%s\n", c[0] - 32, c[0] == 'd' ? " (no USB stick mounted)" : "");
            return;
        }
        strcpy(cwd, np);
        sh_cwd_changed = true;
        return;
    }
    if (!strcmp(c, "umount") || !strcmp(c, "unmount") || !strcmp(c, "eject")) {
        if (!fsx_drive_ready(1)) return term_puts("No USB stick is mounted\n");
        if (fsx_drive(cwd) == 1) strcpy(cwd, "/"), sh_cwd_changed = true;
        fsx_drive_eject(1);
        return term_puts("D: unmounted: the USB stick can be pulled out\n");
    }
    if (!strncmp(c, "cd", 2) && (c[2] == '.' || c[2] == '\\' || c[2] == '/')) {
        char *a[2] = {"cd", c + 2};
        return c_cd(2, a, cwd);
    }
    if (!strcmp(c, "help") || !strcmp(c, "?")) c_help(argc, argv, cwd);
    else if (!strcmp(c, "cd") || !strcmp(c, "chdir")) c_cd(argc, argv, cwd);
    else if (!strcmp(c, "dir") || !strcmp(c, "ls")) c_dir(argc, argv, cwd);
    else if (!strcmp(c, "type") || !strcmp(c, "cat")) c_type(argc, argv, cwd);
    else if (!strcmp(c, "copy") || !strcmp(c, "cp")) c_copy(argc, argv, cwd, false);
    else if (!strcmp(c, "move") || !strcmp(c, "mv") || !strcmp(c, "ren") || !strcmp(c, "rename")) c_copy(argc, argv, cwd, true);
    else if (!strcmp(c, "del") || !strcmp(c, "rm") || !strcmp(c, "erase")) c_del(argc, argv, cwd);
    else if (!strcmp(c, "md") || !strcmp(c, "mkdir")) c_md(argc, argv, cwd);
    else if (!strcmp(c, "rd") || !strcmp(c, "rmdir")) c_rd(argc, argv, cwd);
    else if (!strcmp(c, "cls") || !strcmp(c, "clear")) term_clear();
    else if (!strcmp(c, "mem")) c_mem(argc, argv, cwd);
    else if (!strcmp(c, "ver")) c_ver(argc, argv, cwd);
    else if (!strcmp(c, "date")) c_date(argc, argv, cwd, false);
    else if (!strcmp(c, "time")) c_date(argc, argv, cwd, true);
    else if (!strcmp(c, "tz")) c_tz(argc, argv);
    else if (!strcmp(c, "ntp")) c_ntp(argc, argv);
    else if (!strcmp(c, "mode")) c_mode(argc, argv, cwd);
    else if (!strcmp(c, "view")) c_view(argc, argv, cwd);
    else if (!strcmp(c, "play")) c_play(argc, argv, cwd);
    else if (!strcmp(c, "run")) c_run(argc, argv, cwd);
    else if (!strcmp(c, "lang")) c_lang();
    else if (!strcmp(c, "tcc")) c_tcc(argc, argv, cwd);
    else if (!strcmp(c, "gcc")) c_gcc(argc, argv, cwd);
    else if (!strcmp(c, "uf2")) c_uf2(argc, argv, cwd);
    else if (!strcmp(c, "net")) c_net(argc, argv, cwd);
    else if (!strcmp(c, "font")) {             /* font [vga | terminus] */
        if (argc > 1) {
            const int f = !strcasecmp(argv[1], "terminus") ? VID_FONT_TERMINUS : VID_FONT_VGA;
            vid_set_font(f);
            cfg.font = f;
            config_save();
        }
        term_printf("font: %s\n", vid_font() == VID_FONT_TERMINUS ? "terminus (smooth)" : "vga (frank-linux)");
    }
    else if (!strcmp(c, "lua")) {
        if (argc > 1) {                          /* lua file.lua args: as run */
            char *a[MAXARG + 1];
            a[0] = "run";
            for (int j = 1; j < argc && j < MAXARG; j++) a[j] = argv[j];
            return c_run(argc, a, cwd);
        }
        const uint32_t t0 = time_us_32();
        const int r = lua_run(cwd, 0, NULL);
        after_run("lua", r, time_us_32() - t0);
    }
    else if (!strcmp(c, "echo")) {
        for (int i = 1; i < argc; i++) term_printf("%s%s", argv[i], i + 1 < argc ? " " : "");
        term_putc('\n');
    } else if (!strcmp(c, "restart") || !strcmp(c, "reboot")) frank_reboot_clean(false);
    else if (!strcmp(c, "bootsel")) frank_reboot_clean(true);
    else if (lang_by_cmd(c)) c_lang_run(lang_by_cmd(c), argc, argv, cwd);
    else {
        /* a program by its name: name.c, name.elf in the directory */
        char p[FSX_PATH];
        const char *ext[] = {"", ".elf", ".c", ".rsp", ".lua", ".app"};
        for (unsigned i = 0; i < 6; i++) {
            char n[FSX_PATH];
            snprintf(n, sizeof n, "%s%s", argv[0], ext[i]);
            fsx_join(cwd, n, p);
            const char *d = strrchr(n, '.');
            if (d && fsx_exists(p) && !fsx_is_dir(p) &&
                (!strcasecmp(d, ".elf") || !strcasecmp(d, ".c") || !strcasecmp(d, ".rsp") || !strcasecmp(d, ".lua") ||
                 !strcasecmp(d, ".app"))) {
                char *a[MAXARG + 1];
                a[0] = "run";
                a[1] = n;
                for (int j = 1; j < argc && j < MAXARG - 1; j++) a[j + 1] = argv[j];
                return c_run(argc + 1, a, cwd);
            }
        }
        term_puts("Bad command or file name\n");
    }
}
