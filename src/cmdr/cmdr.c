/*
 * frank-dev — the commander (see cmdr.h): two panels in the manner of Volkov
 * Commander and Norton Commander, a command line, the user screen behind them.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Screen: the panels take rows 0..H-3, the command line row H-2, the function
 * keys row H-1. Behind the panels is the user screen, where commands print;
 * Ctrl+O shows it. A panel: a double frame, a header row, the files in four
 * columns (name, size, date, time), a separator and an information row.
 */
#include "frank/psram.h"
#include "cmdr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "frank/platform.h"
#include "frank/launch.h"
#include "frank/storage.h"
#include "pico.h"
#include "api/audio.h"
#include "fs/fsx.h"
#include "net/net.h"
#include "ide/ide.h"
#include "pico/stdlib.h"
#include "sys/clock.h"
#include "sys/settings.h"
#include "sys/sys.h"
#include "term/term.h"
#include "ui/setup.h"
#include "ui/ui.h"
#include "media/media.h"
#include "util/text.h"
#include "video/vid.h"

/* colours (Volkov Commander's) */
#define A_PANEL   0x1B      /* cyan on blue: frame, files */
#define A_DIR     0x1F      /* white on blue: directories */
#define A_EXEC    0x1A      /* light green on blue: sources and programs */
#define A_HEAD    0x1E      /* yellow on blue: column titles */
#define A_MARK    0x1E      /* yellow on blue: selected files */
#define A_BAR     0x30      /* black on cyan: the cursor bar, the active title */
#define A_BARMARK 0x34      /* red on cyan: a selected file under the bar (yellow on cyan is hard to read) */
#define A_CMD     0x07      /* the command line */

typedef struct {
    char path[FSX_PATH];
    char last[FSX_DRIVES][FSX_PATH];    /* where the panel was on each drive */
    fsx_list_t l;
    int cur, top;
    fsx_sort_t sort;
} panel_t;

static panel_t P[2];
static int act;                     /* the active panel */
static bool panels_on = true;
#define show_hidden cfg.show_hidden     /* sys/settings.h */
static ui_line_t cmd;
static uint32_t user_scr[VID_MAX_COLS * VID_MAX_ROWS] FRANK_PSRAM_BSS;   /* behind the panels */
static int user_cx, user_cy;
bool sh_cwd_changed;

#define HIST 16
static char hist[HIST][128];
static int hist_n, hist_pos;

/* ---- geometry ---- */
static int W, H;
static int px(int i) { return i ? W / 2 : 0; }
static int pw(int i) { return i ? W - W / 2 : W / 2; }
static int ph(void) { return H - 2; }
static int list_rows(void) { return ph() - 5; }          /* rows 2 .. ph-4 */
static int name_w(int i) { return pw(i) - 2 - 25; }      /* name | size(9) | date(8) | time(5) */

static bool is_exec(const char *name) {
    const char *d = strrchr(name, '.');
    if (!d) return false;
    return !strcasecmp(d, ".c") || !strcasecmp(d, ".elf") || !strcasecmp(d, ".lua") || !strcasecmp(d, ".h") ||
           !strcasecmp(d, ".rsp") || !strcasecmp(d, ".uf2") || !strcasecmp(d, ".app");
}

static fsx_entry_t *cur_entry(panel_t *p) { return p->l.n ? &p->l.e[p->cur] : NULL; }

static int marked(panel_t *p, uint64_t *bytes) {
    int n = 0;
    uint64_t b = 0;
    for (int i = 0; i < p->l.n; i++)
        if (p->l.e[i].mark) n++, b += p->l.e[i].size;
    if (bytes) *bytes = b;
    return n;
}

static void fmt_size(uint32_t s, char *out) {
    if (s < 1000000000u) snprintf(out, 10, "%9lu", (unsigned long)s);
    else snprintf(out, 10, "%8luK", (unsigned long)(s / 1024));
}

static void fmt_date(uint16_t d, char *out) {
    snprintf(out, 9, "%02u.%02u.%02u", d & 31, (d >> 5) & 15, ((d >> 9) + 1980) % 100);
}

static void fmt_time(uint16_t t, char *out) { snprintf(out, 6, "%02u:%02u", (t >> 11) % 24, (t >> 5) & 63); }

/* ---- drawing ---- */

static void draw_entry(int i, int row, const fsx_entry_t *e, bool bar) {
    const int x = px(i) + 1, y = 2 + row, nw = name_w(i);
    uint8_t a = A_PANEL;
    if (e) {
        if (e->attr & AM_DIR) a = A_DIR;
        else if (is_exec(e->name)) a = A_EXEC;
        if (e->mark) a = A_MARK;
    }
    if (bar) a = e && e->mark ? A_BARMARK : A_BAR;
    const uint8_t sep = bar ? a : A_PANEL;
    if (!e) {
        scr_fill(x, y, nw, 1, ' ', a);
        scr_put(x + nw, y, 0x2502, sep);
        scr_fill(x + nw + 1, y, 9, 1, ' ', a);
        scr_put(x + nw + 10, y, 0x2502, sep);
        scr_fill(x + nw + 11, y, 8, 1, ' ', a);
        scr_put(x + nw + 19, y, 0x2502, sep);
        scr_fill(x + nw + 20, y, 5, 1, ' ', a);
        return;
    }
    scr_putsn(x, y, e->name, nw, a, true);
    if (e->width > nw) scr_put(x + nw - 1, y, '}', a);
    scr_put(x + nw, y, 0x2502, sep);
    char s[16];
    if (!strcmp(e->name, "..")) scr_puts(x + nw + 1, y, "►UP--DIR◄", a);
    else if (e->attr & AM_DIR) scr_puts(x + nw + 1, y, "►SUB-DIR◄", a);
    else fmt_size(e->size, s), scr_puts(x + nw + 1, y, s, a);
    scr_put(x + nw + 10, y, 0x2502, sep);
    if (e->date) fmt_date(e->date, s); else strcpy(s, "        ");
    scr_puts(x + nw + 11, y, s, a);
    scr_put(x + nw + 19, y, 0x2502, sep);
    if (e->date) fmt_time(e->time, s); else strcpy(s, "     ");
    scr_puts(x + nw + 20, y, s, a);
}

static void draw_panel(int i) {
    panel_t *p = &P[i];
    const int x = px(i), w = pw(i), h = ph(), nw = name_w(i);
    ui_frame(x, 0, w, h, A_PANEL, true, NULL);
    /* the column lines and their junctions */
    for (int y = 1; y < h - 3; y++) {
        scr_fill(x + 1, y, w - 2, 1, ' ', A_PANEL);
        scr_put(x + 1 + nw, y, 0x2502, A_PANEL);
        scr_put(x + 1 + nw + 10, y, 0x2502, A_PANEL);
        scr_put(x + 1 + nw + 19, y, 0x2502, A_PANEL);
    }
    scr_put(x + 1 + nw, 0, 0x2564, A_PANEL);
    scr_put(x + 1 + nw + 10, 0, 0x2564, A_PANEL);
    scr_put(x + 1 + nw + 19, 0, 0x2564, A_PANEL);
    scr_put(x, h - 3, 0x255F, A_PANEL);
    scr_fill(x + 1, h - 3, w - 2, 1, 0x2500, A_PANEL);
    scr_put(x + w - 1, h - 3, 0x2562, A_PANEL);
    scr_put(x + 1 + nw, h - 3, 0x2534, A_PANEL);
    scr_put(x + 1 + nw + 10, h - 3, 0x2534, A_PANEL);
    scr_put(x + 1 + nw + 19, h - 3, 0x2534, A_PANEL);
    scr_puts(x + 1 + (nw - 4) / 2, 1, "Name", A_HEAD);
    scr_puts(x + 1 + nw + 3, 1, "Size", A_HEAD);
    scr_puts(x + 1 + nw + 13, 1, "Date", A_HEAD);
    scr_puts(x + 1 + nw + 20, 1, "Time", A_HEAD);
    /* the title: the path, highlighted on the active panel */
    char t[FSX_PATH + 8];
    fsx_display(p->path, t, sizeof t);
    int tl = utf8_len(t);
    const char *ts = t;
    if (tl > w - 4) ts = t + utf8_offset(t, tl - (w - 4)), tl = w - 4;
    const int tx = x + (w - tl) / 2;
    const uint8_t ta = i == act ? A_BAR : A_PANEL;
    scr_put(tx - 1, 0, ' ', ta);
    scr_puts(tx, 0, ts, ta);
    scr_put(tx + tl, 0, ' ', ta);
    /* the files */
    const int rows = list_rows();
    for (int r = 0; r < rows; r++) {
        const int k = p->top + r;
        draw_entry(i, r, k < p->l.n ? &p->l.e[k] : NULL, i == act && k == p->cur && k < p->l.n);
    }
    /* the information row */
    const int iy = h - 2;
    scr_fill(x + 1, iy, w - 2, 1, ' ', A_PANEL);
    uint64_t bytes;
    const int nm = marked(p, &bytes);
    char s[96];
    if (nm) {
        snprintf(s, sizeof s, "%llu bytes in %d selected file%s", (unsigned long long)bytes, nm, nm == 1 ? "" : "s");
        const int sl = utf8_len(s);
        scr_putsn(x + 1 + (w - 2 - sl > 0 ? (w - 2 - sl) / 2 : 0), iy, s, w - 2, A_MARK, false);
    } else if (cur_entry(p)) {
        const fsx_entry_t *e = cur_entry(p);
        scr_putsn(x + 1, iy, e->name, nw, A_PANEL, false);
        char z[16];
        if (!strcmp(e->name, "..")) strcpy(z, "►UP--DIR◄");
        else if (e->attr & AM_DIR) strcpy(z, "►SUB-DIR◄");
        else fmt_size(e->size, z);
        scr_puts(x + 1 + nw + 1, iy, z, A_PANEL);
        if (e->date) {
            fmt_date(e->date, z), scr_puts(x + 1 + nw + 11, iy, z, A_PANEL);
            fmt_time(e->time, z), scr_puts(x + 1 + nw + 20, iy, z, A_PANEL);
        }
    }
}

static void prompt(char *out, int cap) {
    char d[FSX_PATH + 4];
    fsx_display(P[act].path, d, sizeof d);
    snprintf(out, (size_t)cap, "%s>", d);
}

static void draw_cmdline(void) {
    char pr[FSX_PATH + 8];
    prompt(pr, sizeof pr);
    int pl = utf8_len(pr);
    const char *ps = pr;
    if (pl > W / 2) ps = pr + utf8_offset(pr, pl - W / 2), pl = W / 2;
    scr_fill(0, H - 2, W, 1, ' ', A_CMD);
    scr_puts(0, H - 2, ps, A_CMD);
    /* the keyboard's layout at the right end: EN or RU */
    scr_puts(W - 2, H - 2, kbd_russian() ? "RU" : "EN", kbd_russian() ? 0x1E : 0x17);
    ui_line_draw(&cmd, pl, H - 2, W - pl - 4, A_CMD, true);
}

static const char *const keys_main[10] = {"Help", "Menu", "View", "Edit", "Copy", "RenMov", "Mkdir", "Delete", "PullDn", "Quit"};

static void draw_clock(void) {
    static unsigned layout_seen;
    if (kbd_layout_changes() != layout_seen) {         /* RU/EN switched: the indicator */
        layout_seen = kbd_layout_changes();
        draw_cmdline();
    }
    frank_rtc_time_t t;
    if (!panels_on || !clock_now(&t)) return;
    char s[8];
    snprintf(s, sizeof s, "%02u:%02u", t.hour, t.min);
    scr_puts(W - 6, 0, s, A_BAR);
}

static void draw_all(void) {
    W = vid_cols(), H = vid_rows();
    if (panels_on) {
        draw_panel(0);
        draw_panel(1);
        draw_clock();
    }
    draw_cmdline();
    ui_keybar(H - 1, keys_main);
}

/* the user screen: saved when the panels go up, put back when they go */
static void save_user(void) {
    memcpy(user_scr, vid_cells(), (size_t)(W * (H - 2)) * sizeof(uint32_t));
    term_where(&user_cx, &user_cy);
}
static void restore_user(void) {
    memcpy(vid_cells(), user_scr, (size_t)(W * (H - 2)) * sizeof(uint32_t));
    term_goto(user_cx, user_cy);
}

void cmdr_user_enter(void) {
    W = vid_cols(), H = vid_rows();
    restore_user();
    scr_fill(0, H - 2, W, 2, ' ', 0x07);
    term_window(0, 0, W, H - 2);
    term_goto(user_cx, user_cy);
    term_attr(0x07);
    term_show_cursor(true);
}

void cmdr_user_leave(void) {
    term_where(&user_cx, &user_cy);
    save_user();
}

static void show_panels(bool on) {
    if (on == panels_on) return;
    if (on) save_user();
    else restore_user();
    panels_on = on;
    draw_all();
}

/* ---- panel contents ---- */

static void fix_cursor(panel_t *p) {
    if (p->cur >= p->l.n) p->cur = p->l.n - 1;
    if (p->cur < 0) p->cur = 0;
    const int rows = list_rows();
    if (p->cur < p->top) p->top = p->cur;
    if (p->cur >= p->top + rows) p->top = p->cur - rows + 1;
    if (p->top < 0) p->top = 0;
}

static void find_name(panel_t *p, const char *name) {
    for (int i = 0; i < p->l.n; i++)
        if (!strcmp(p->l.e[i].name, name)) {
            p->cur = i;
            break;
        }
    fix_cursor(p);
}

static void reread(panel_t *p, const char *keep) {
    char k[FSX_PATH] = "";
    if (keep) strncpy(k, keep, sizeof k - 1);
    else if (cur_entry(p)) strncpy(k, cur_entry(p)->name, sizeof k - 1);
    FRESULT r = fsx_list_read(&p->l, p->path, show_hidden);
    if (r != FR_OK && !fsx_is_root(p->path)) {       /* gone: the drive's root */
        strcpy(p->path, fsx_root(fsx_drive(p->path)));
        r = fsx_list_read(&p->l, p->path, show_hidden);
    }
    if (r != FR_OK && fsx_drive(p->path)) {          /* the drive is gone: the card */
        strcpy(p->path, "/");
        r = fsx_list_read(&p->l, p->path, show_hidden);
    }
    fsx_list_sort(&p->l, p->sort);
    p->cur = 0;
    if (k[0]) find_name(p, k);
    fix_cursor(p);
}

static void reread_both(void) {
    reread(&P[0], NULL);
    reread(&P[1], NULL);
}

static void enter_dir(panel_t *p, const char *name) {
    char np[FSX_PATH], back[FSX_PATH] = "";
    if (!strcmp(name, "..")) strncpy(back, fsx_name(p->path), sizeof back - 1);
    fsx_join(p->path, name, np);
    if (!fsx_is_dir(np)) return;
    strcpy(p->path, np);
    p->top = 0;
    reread(p, back[0] ? back : "..");
}

/* ---- drives ---- */

static void unmount_usb(void);

/* the panel to a drive: where it was on it, or its root */
static void set_drive(panel_t *p, int drive) {
    strcpy(p->last[fsx_drive(p->path)], p->path);
    const char *to = p->last[drive][0] && fsx_is_dir(p->last[drive]) ? p->last[drive] : fsx_root(drive);
    strcpy(p->path, to);
    p->cur = p->top = 0;
    reread(p, NULL);
}

static void drive_label(int drive, char *out, int cap) {
    if (drive == 0) snprintf(out, (size_t)cap, "~C: the card");
    else if (fsx_drive_ready(drive))
        snprintf(out, (size_t)cap, "~D: USB stick\t%lu MB", (unsigned long)(frank_usb_disk_sectors() / 2048));
    else snprintf(out, (size_t)cap, "~D: USB stick\tnone");
}

/* Alt+F1 / Alt+F2: the drive of a panel (and unmounting the stick) */
static void drive_menu(int i) {
    panel_t *p = &P[i];
    char items[160], c[48], d[48];
    drive_label(0, c, sizeof c);
    drive_label(1, d, sizeof d);
    const bool usb = fsx_drive_ready(1);
    snprintf(items, sizeof items, "%s|%s%s", c, d, usb ? "|-|~Unmount the stick" : "");
    const int s = ui_menu(i ? "Right" : "Left", items, px(i) + 2, 1, fsx_drive(p->path));
    if (s == 0 || s == 1) {
        if (s == 1 && !usb) {
            ui_msg(&UI_DIALOG, "Drive D:", "No USB stick is mounted.\nPlug one into the USB host port (through the hub).", "OK");
            return;
        }
        set_drive(p, s);
    } else if (s == 3) {
        unmount_usb();
    }
}

static void unmount_usb(void) {
    if (!fsx_drive_ready(1)) {
        ui_msg(&UI_DIALOG, "Unmount", "No USB stick is mounted.", "OK");
        return;
    }
    for (int k = 0; k < 2; k++)
        if (fsx_drive(P[k].path)) set_drive(&P[k], 0);
    fsx_drive_eject(1);
    ui_msg(&UI_DIALOG, "Unmount", "The USB stick is unmounted: it can be pulled out.\nPlug it in again to use it.", "OK");
}

/* a stick came or went (polled while the commander waits for a key) */
static bool drives_changed(void) {
    const int c = fsx_drives_poll();
    if (!c) return false;
    if (c > 0) {
        /* the other panel shows the new drive, unless one does already */
        if (!fsx_drive(P[0].path) && !fsx_drive(P[1].path)) set_drive(&P[act ^ 1], c - 1);
    } else {
        for (int k = 0; k < 2; k++)
            if (fsx_drive(P[k].path) == -c - 1) set_drive(&P[k], 0);
    }
    return true;
}

/* ---- operations ---- */

typedef struct {
    ui_progress_t pg;
    const char *title;
    uint32_t last_us;
    bool cancelled;
} op_ctx_t;

static bool op_progress(void *c, const char *src, uint64_t done, uint64_t size) {
    op_ctx_t *o = c;
    const uint32_t now = time_us_32();
    if (now - o->last_us < 100000u && done != size) return true;
    o->last_us = now;
    char l1[FSX_PATH + 8], l2[64];
    fsx_display(src, l1, sizeof l1);
    if (size) snprintf(l2, sizeof l2, "%llu of %llu KB", (unsigned long long)(done / 1024), (unsigned long long)(size / 1024));
    else l2[0] = 0;
    if (!ui_progress_update(&o->pg, l1, l2, size ? (int)(done * 1000 / size) : 0)) o->cancelled = true;
    return !o->cancelled;
}

static int op_exists(void *c, const char *dst) {
    (void)c;
    char m[FSX_PATH + 32], d[FSX_PATH + 4];
    fsx_display(dst, d, sizeof d);
    snprintf(m, sizeof m, "The file already exists:\n%s", d);
    const int a = ui_msg(&UI_ERROR, "Warning", m, "Overwrite|All|Skip|Cancel");
    return a < 0 ? 3 : a;
}

static void error_box(const char *what, const char *path, FRESULT r) {
    char m[FSX_PATH + 96], d[FSX_PATH + 4];
    fsx_display(path, d, sizeof d);
    snprintf(m, sizeof m, "%s\n%s\n%s", what, d, fsx_error(r));
    ui_msg(&UI_ERROR, "Error", m, "OK");
}

/* the files an operation works on: the marked ones, or the one under the bar */
static int targets(panel_t *p, int *idx, int cap) {
    int n = 0;
    for (int i = 0; i < p->l.n && n < cap; i++)
        if (p->l.e[i].mark) idx[n++] = i;
    if (!n && cur_entry(p) && strcmp(cur_entry(p)->name, "..")) idx[n++] = p->cur;
    return n;
}

static void copy_move(bool move) {
    panel_t *p = &P[act], *o = &P[act ^ 1];
    static int idx[1024] FRANK_PSRAM_BSS;
    const int n = targets(p, idx, 1024);
    if (!n) return;
    char dest[FSX_PATH + 4], q[FSX_PATH + 64];
    fsx_display(o->path, dest, sizeof dest);
    if (n == 1) snprintf(q, sizeof q, "%s \"%s\" to:", move ? "Rename or move" : "Copy", p->l.e[idx[0]].name);
    else snprintf(q, sizeof q, "%s %d files to:", move ? "Move" : "Copy", n);
    if (!ui_input(move ? "Rename/Move" : "Copy", q, dest, sizeof dest) || !dest[0]) return;
    char dpath[FSX_PATH];
    fsx_join(p->path, dest, dpath);
    const bool into_dir = fsx_is_dir(dpath);
    if (!into_dir && n > 1) {
        error_box("Not a directory:", dpath, FR_NO_PATH);
        return;
    }
    op_ctx_t c = {.title = move ? "Move" : "Copy"};
    fsx_op_t op = {.progress = op_progress, .exists = op_exists, .ctx = &c};
    ui_progress_open(&c.pg, c.title);
    char last[FSX_PATH] = "";
    for (int i = 0; i < n; i++) {
        fsx_entry_t *e = &p->l.e[idx[i]];
        char src[FSX_PATH], dst[FSX_PATH];
        fsx_join(p->path, e->name, src);
        if (into_dir) fsx_join(dpath, e->name, dst);
        else strcpy(dst, dpath);
        if (!strcmp(src, dst)) continue;
        const FRESULT r = move ? fsx_move(&op, src, dst) : fsx_copy(&op, src, dst);
        if (r != FR_OK) {
            ui_progress_close(&c.pg);
            if (!c.cancelled) error_box(move ? "Cannot move" : "Cannot copy", src, r);
            goto done;
        }
        e->mark = 0;
        strcpy(last, fsx_name(dst));
    }
    ui_progress_close(&c.pg);
done:
    reread(p, NULL);
    reread(o, last[0] ? last : NULL);
}

static void delete_files(void) {
    panel_t *p = &P[act];
    static int idx[1024] FRANK_PSRAM_BSS;
    const int n = targets(p, idx, 1024);
    if (!n) return;
    char q[FSX_PATH + 64];
    if (n == 1) snprintf(q, sizeof q, "Delete \"%s\"%s?", p->l.e[idx[0]].name, (p->l.e[idx[0]].attr & AM_DIR) ? " and everything in it" : "");
    else snprintf(q, sizeof q, "Delete %d files?", n);
    if (ui_msg(&UI_ERROR, "Delete", q, "Delete|Cancel") != 0) return;
    op_ctx_t c = {.title = "Delete"};
    fsx_op_t op = {.progress = op_progress, .ctx = &c};
    ui_progress_open(&c.pg, "Delete");
    const int keep = p->cur;
    for (int i = 0; i < n; i++) {
        char path[FSX_PATH];
        fsx_join(p->path, p->l.e[idx[i]].name, path);
        const FRESULT r = fsx_delete(&op, path);
        if (r != FR_OK) {
            ui_progress_close(&c.pg);
            if (!c.cancelled) error_box("Cannot delete", path, r);
            reread_both();
            return;
        }
    }
    ui_progress_close(&c.pg);
    reread(p, "");
    p->cur = keep;
    fix_cursor(p);
    reread(&P[act ^ 1], NULL);
}

static void make_dir(void) {
    panel_t *p = &P[act];
    char name[FSX_PATH] = "";
    if (!ui_input("Make directory", "Create the directory:", name, sizeof name) || !name[0]) return;
    char path[FSX_PATH];
    fsx_join(p->path, name, path);
    const FRESULT r = f_mkdir(path);
    if (r != FR_OK) error_box("Cannot create", path, r);
    reread(p, fsx_name(path));
    reread(&P[act ^ 1], NULL);
}

static void view_current(void) {
    panel_t *p = &P[act];
    fsx_entry_t *e = cur_entry(p);
    if (!e || (e->attr & AM_DIR)) return;
    char path[FSX_PATH];
    fsx_join(p->path, e->name, path);
    if (image_is(path)) image_view(path);
    else if (music_is(path)) music_view(path);
    else cmdr_view(path);
    draw_all();
}

static void help(void) {
    ui_msg(&UI_DIALOG, "Help",
           "Tab: the other panel     Ins: select     + - *: select by mask\n"
           "Enter: open a directory, run a program, view a file\n"
           "F3 view  F4 edit  F5 copy  F6 rename/move  F7 mkdir  F8 delete\n"
           "F9 menu  F10 quit   Ctrl+O: the user screen   Ctrl+R: re-read\n"
           "Ctrl+F3..F6: sort by name, extension, time, size\n"
           "Ctrl+Enter: the name to the command line   Ctrl+E: history\n"
           "Alt+letter: jump to a name   Ctrl+H: hidden files\n"
           "Alt+F1, Alt+F2: a panel's drive (C: the card, D: a USB stick)\n"
           "Win+F12: Setup (the screen, sound, keys, network, clock), from anywhere\n"
           "Type HELP on the command line for the commands",
           "OK");
}

/* select or unselect by a mask like "*.c" (case blind, * and ?) */
static bool wild(const char *m, const char *s) {
    if (!*m) return !*s;
    if (*m == '*') {
        for (;; s++) {
            if (wild(m + 1, s)) return true;
            if (!*s) return false;
        }
    }
    if (!*s) return false;
    const char a = *m >= 'A' && *m <= 'Z' ? (char)(*m + 32) : *m, b = *s >= 'A' && *s <= 'Z' ? (char)(*s + 32) : *s;
    return (*m == '?' || a == b) && wild(m + 1, s + 1);
}

static void select_mask(bool on) {
    static char mask[64] = "*";
    if (!ui_input(on ? "Select" : "Unselect", "Files matching:", mask, sizeof mask)) return;
    panel_t *p = &P[act];
    for (int i = 0; i < p->l.n; i++)
        if (strcmp(p->l.e[i].name, "..") && !(p->l.e[i].attr & AM_DIR) && wild(mask, p->l.e[i].name)) p->l.e[i].mark = on;
}

static void pulldown(void) {
    panel_t *p = &P[act];
    const int s = ui_menu(act ? "Right" : "Left",
                          "Sort by ~name|Sort by ~extension|Sort by ~time|Sort by si~ze|~Unsorted|-|~Re-read|"
                          "~Hidden files on/off|-|~640x480|~800x600|~Font...|-|~Audio output...|~Volume...|~Network...|~Keyboard...|-|"
                          "~Drive...\tAlt+F1|Unmount the USB ~stick|-|~Setup...\tWin+F12",
                          px(act) + 2, 1, (int)p->sort);
    if (s == 18) drive_menu(act);
    else if (s == 19) unmount_usb();
    else if (s == 21) setup_open();
    else if (s >= 0 && s <= 4) {
        p->sort = (fsx_sort_t)s;
        reread(p, NULL);
    } else if (s == 6) reread(p, NULL);
    else if (s == 7) show_hidden = !show_hidden, config_save(), reread_both();
    else if (s == 9) sys_request_res(VID_640x480);
    else if (s == 10) sys_request_res(VID_800x600);
    else if (s == 13) {
        const int o = ui_menu("Audio", "~Automatic (the DAC or PWM)|~I2S DAC|~PWM|~HDMI only", -1, -1, cfg.audio_out);
        if (o >= 0) {
            cfg.audio_out = o;
            audio_apply();
            config_save();
            char m[64];
            snprintf(m, sizeof m, "Sound goes to HDMI and %s", audio_output_name());
            if (o == 3) snprintf(m, sizeof m, "Sound goes to HDMI only");
            ui_msg(&UI_DIALOG, "Audio", m, "OK");
        }
    } else if (s == 11) {
        const int f = ui_menu("Font", "~VGA (frank-linux)|~Terminus (smooth)", -1, -1, vid_font());
        if (f >= 0) vid_set_font(f), cfg.font = f, config_save();
    } else if (s == 16) {
        const int k = ui_menu("RU/EN switch", "~Alt+Shift|~Ctrl+Shift|Alt+~Space", -1, -1, cfg.kbd_switch);
        if (k >= 0) kbd_set_switch(k), cfg.kbd_switch = k, config_save();
    } else if (s == 15) {
        setup_network();
    } else if (s == 14) {
        char v[8];
        snprintf(v, sizeof v, "%d", cfg.volume);
        if (ui_input("Volume", "Volume for programs (0..100):", v, sizeof v) && atoi(v) >= 0 && atoi(v) <= 100) {
            cfg.volume = atoi(v);
            audio_apply();
            config_save();
        }
    }
}

static void quit_menu(void) {
    const int s = ui_menu("Quit", "~Restart|Restart to ~BOOTSEL (USB drive)|~Cancel", -1, -1, 2);
    if (s == 0) frank_reboot_clean(false);
    if (s == 1) frank_reboot_clean(true);
}

/* ---- the command line ---- */

static void run_command(const char *line) {
    if (hist_n == 0 || strcmp(hist[(hist_n - 1) % HIST], line)) {
        strncpy(hist[hist_n % HIST], line, sizeof hist[0] - 1);
        hist_n++;
    }
    hist_pos = hist_n;
    /* "edit [file]": the IDE takes the whole screen, not the user screen */
    if (!strncasecmp(line, "edit", 4) && (line[4] == ' ' || !line[4])) {
        const char *a = line + 4;
        while (*a == ' ') a++;
        char path[FSX_PATH] = "";
        if (*a) {
            char arg[FSX_PATH];
            strncpy(arg, a, sizeof arg - 1);
            arg[sizeof arg - 1] = 0;
            char *q = arg;
            if (*q == '"') {
                q++;
                char *e = strchr(q, '"');
                if (e) *e = 0;
            }
            fsx_join(P[act].path, q, path);
        }
        ide_edit(path[0] ? path : NULL, P[act].path);
        reread_both();
        draw_all();
        return;
    }
    const bool was_on = panels_on;
    if (panels_on) {          /* the user screen is in user_scr while the panels are up */
        panels_on = false;
        restore_user();
    }
    term_window(0, 0, W, H - 2);
    term_goto(user_cx, user_cy);
    term_attr(0x07);
    char pr[FSX_PATH + 8];
    prompt(pr, sizeof pr);
    term_puts(pr);
    term_puts(line);
    term_putc('\n');
    sh_cwd_changed = false;
    char cwd[FSX_PATH];
    strcpy(cwd, P[act].path);
    frank_crumb(STAGE_SHELL, 0);
    sh_exec(line, cwd);
    if (sh_cwd_changed) {
        strcpy(P[act].path, cwd);
        reread(&P[act], NULL);
    }
    term_where(&user_cx, &user_cy);
    save_user();
    W = vid_cols(), H = vid_rows();
    if (was_on) panels_on = true;
    reread_both();            /* a command may have changed files, shown or not */
    draw_all();
}

/* ---- launching a UF2 (frank/launch.h) ---- */

/* the boards a file name speaks of, as frank-kickstart reads them ("m2p2",
 * "_m1_", "z0"): false when it names others and not this one */
static bool for_this_board(const char *name) {
    static const struct { const char *tok, *board; } toks[] = {
        {"m1", "M1"}, {"m1p2", "M1"}, {"m2", "M2"}, {"m2p2", "M2"}, {"z0", "Z0"}, {"z0p2", "Z0"},
    };
    bool other = false;
    for (const char *p = name; *p;) {
        while (*p && !((*p | 0x20) >= 'a' && (*p | 0x20) <= 'z') && !(*p >= '0' && *p <= '9')) p++;
        const char *s = p;
        while (*p && (((*p | 0x20) >= 'a' && (*p | 0x20) <= 'z') || (*p >= '0' && *p <= '9'))) p++;
        for (unsigned i = 0; i < sizeof toks / sizeof toks[0]; i++)
            if ((size_t)(p - s) == strlen(toks[i].tok) && !strncasecmp(s, toks[i].tok, (size_t)(p - s))) {
                if (!strcmp(toks[i].board, FRANK_BOARD_ID)) return true;
                other = true;
            }
    }
    return !other;
}

/* "Checking" while the flash holds the same, "Writing" once a sector differs */
static void launch_progress(uint32_t done, uint32_t total, uint32_t written, void *ctx) {
    ui_progress_t *pg = ctx;
    static uint32_t last;
    const uint32_t now = time_us_32();
    if (now - last < 100000u && done != total) return;
    last = now;
    char l2[64];
    if (written) snprintf(l2, sizeof l2, "%lu of %lu KB, %lu KB written", (unsigned long)(done / 4),
                          (unsigned long)(total / 4), (unsigned long)written * 4);
    else snprintf(l2, sizeof l2, "%lu of %lu KB", (unsigned long)(done / 4), (unsigned long)(total / 4));
    ui_progress_show(pg, written ? "Writing it into the flash..." : "Checking the flash...", l2,
                     total ? (int)((uint64_t)done * 1000 / total) : 0);
}

/* the file now: size and FAT date << 16 | time (0, 0 when it cannot be read) */
static void file_stamp(const char *path, unsigned long *size, unsigned long *stamp) {
    FILINFO fi;
    *size = *stamp = 0;
    if (f_stat(path, &fi) == FR_OK) *size = (unsigned long)fi.fsize, *stamp = (unsigned long)fi.fdate << 16 | fi.ftime;
}

static void launch_uf2(const char *path, bool ask) {
    char d[FSX_PATH + 4], m[FSX_PATH + 320];
    fsx_display(path, d, sizeof d);
    if (!frank_launch_available()) {
        ui_msg(&UI_ERROR, "Launch", "This build of frank-dev cannot launch firmware.", "OK");
        return;
    }
    if (fsx_drive(path) != 0) {
        ui_msg(&UI_ERROR, "Launch", "Launch firmware from the card (C:):\nit is read again at every start.", "OK");
        return;
    }
    frank_uf2_info_t info;
    if (frank_uf2_check(path, &info) != FRANK_UF2_OK) {
        snprintf(m, sizeof m, "%s\ncannot be launched: %s.", d, frank_uf2_status_text(info.status));
        ui_msg(&UI_ERROR, "Launch", m, "OK");
        return;
    }
    if (!for_this_board(fsx_name(path))) {
        snprintf(m, sizeof m, "%s\nseems to be built for another board (this is %s).\nLaunch it anyway?", d, FRANK_BOARD_ID);
        if (ui_msg(&UI_ERROR, "Launch", m, "Launch|Cancel") != 0) return;
    }
    /* the same file as the image in the flash (path, size, date, and its first
     * sector against the one kept): started without reading it all again */
    unsigned long size, stamp;
    file_stamp(path, &size, &stamp);
    const bool same = !strcmp(path, cfg.launch) && size && size == cfg.launch_size && stamp == cfg.launch_stamp &&
                      frank_uf2_is_installed(path);
    if (same)
        snprintf(m, sizeof m,
                 "Launch %s?\n\n"
                 "It is in the flash already: it starts at once.\n"
                 "frank-dev stays: at every power-on it counts down 4 seconds\n"
                 "first, and a key there brings frank-dev back.",
                 fsx_name(path));
    else
        snprintf(m, sizeof m,
                 "Launch %s?\n\n"
                 "It is written into the flash (%lu KB) and started.\n"
                 "frank-dev stays: at every power-on it counts down 4 seconds\n"
                 "first, and a key there brings frank-dev back.",
                 fsx_name(path), (unsigned long)(info.bytes / 1024));
    if (ask && ui_msg(&UI_DIALOG, "Launch", m, "Launch|Cancel") != 0) return;
    if (same) {
        cfg.launch_auto = true;
        config_save();
        frank_launch_boot();
    }
    ui_progress_t pg;
    ui_progress_open(&pg, "Launch");
    ui_progress_show(&pg, "Checking the flash...", "", 0);
    const bool ok = frank_uf2_flash(path, launch_progress, &pg);
    if (!ok) {
        ui_progress_close(&pg);
        error_box("Cannot write", path, FR_DISK_ERR);
        return;
    }
    ui_progress_show(&pg, "Starting it...", "", 1000);
    snprintf(cfg.launch, sizeof cfg.launch, "%s", path);
    cfg.launch_size = size, cfg.launch_stamp = stamp;
    cfg.launch_auto = true;
    config_save();
    frank_launch_boot();
}

void cmdr_launch_uf2(const char *path) { launch_uf2(path, true); }
void cmdr_launch_uf2_now(const char *path) { launch_uf2(path, false); }

static void open_current(void) {
    panel_t *p = &P[act];
    fsx_entry_t *e = cur_entry(p);
    if (!e) return;
    if (e->attr & AM_DIR) {
        enter_dir(p, e->name);
        return;
    }
    const char *d = strrchr(e->name, '.');
    if (d && !strcasecmp(d, ".uf2")) {
        char path[FSX_PATH];
        fsx_join(p->path, e->name, path);
        cmdr_launch_uf2(path);
        draw_all();
        return;
    }
    if (d && (!strcasecmp(d, ".c") || !strcasecmp(d, ".elf") || !strcasecmp(d, ".rsp") || !strcasecmp(d, ".lua") ||
              !strcasecmp(d, ".app"))) {
        char line[FSX_PATH + 8];
        snprintf(line, sizeof line, "run %s", e->name);
        run_command(line);
        return;
    }
    view_current();
}

/* ---- the loop ---- */

static void redraw_after_res(void) {
    W = vid_cols(), H = vid_rows();
    memset(user_scr, 0, sizeof user_scr);
    for (int i = 0; i < W * (H - 2); i++) user_scr[i] = VID_CELL(vid_glyph(' '), 0x07);
    user_cx = user_cy = 0;
    fix_cursor(&P[0]);
    fix_cursor(&P[1]);
    draw_all();
}

static void banner(void) {
    W = vid_cols(), H = vid_rows();
    term_window(0, 0, W, H - 2);
    term_attr(0x07);
    term_clear();
    term_attr(0x0F);
    term_puts("frank-dev " FW_VERSION);
    term_attr(0x07);
    term_puts("  a C workstation for the FRANK boards\nType HELP for the commands, F1 for the keys.\n");
    term_where(&user_cx, &user_cy);
    save_user();
}

void cmdr_run(void) {
    W = vid_cols(), H = vid_rows();
    strcpy(P[0].path, "/");
    strcpy(P[1].path, "/");
    ui_line_init(&cmd, "", 200);
    banner();
    reread_both();
    draw_all();
    sys_set_idle(draw_clock);
    sys_set_redraw(redraw_after_res);

    for (;;) {
        kbd_key_t k;
        if (!sys_key(&k, 500)) {          /* nobody typing: a USB stick may have come or gone */
            static unsigned setup_seen;
            bool redraw = drives_changed();
            if (setup_generation() != setup_seen) {      /* Setup changed what the panels show */
                setup_seen = setup_generation();
                if (!fsx_drive_ready(1))
                    for (int k2 = 0; k2 < 2; k2++)
                        if (fsx_drive(P[k2].path)) set_drive(&P[k2], 0);
                reread_both();
                redraw = true;
            }
            if (redraw) draw_all();
            continue;
        }
        panel_t *p = &P[act];
        const bool ctrl = k.mods & KMOD_CTRL, alt = k.mods & KMOD_ALT, shift = k.mods & KMOD_SHIFT;
        const bool cmd_empty = cmd.len == 0;
        const int rows = list_rows();
        const int old_cur = p->cur;
        (void)shift;

        if (ctrl && k.code == 'o') {
            show_panels(!panels_on);
            continue;
        }
        if (!panels_on && k.code != KEY_ENTER && !KEY_IS_CHAR(k.code) && k.code != KEY_BS && k.code != KEY_ESC &&
            k.code != KEY_LEFT && k.code != KEY_RIGHT && k.code != KEY_HOME && k.code != KEY_END && k.code != KEY_DEL) {
            /* panels hidden: only the command line and Ctrl+O */
            if (!(ctrl && k.code == 'e')) continue;
        }

        if (ctrl && k.code == KEY_ENTER) {
            if (cur_entry(p)) {
                char t[FSX_PATH + 2];
                snprintf(t, sizeof t, "%s ", cur_entry(p)->name);
                ui_line_insert(&cmd, t);
            }
        } else if (k.code == KEY_ENTER) {
            if (!cmd_empty) {
                char line[UI_LINE_MAX * 4];
                ui_line_get(&cmd, line, sizeof line);
                ui_line_set(&cmd, "");
                run_command(line);
                continue;
            }
            if (panels_on) open_current();
        } else if (ctrl && (k.code == 'e' || k.code == 'x')) {
            if (hist_n) {
                hist_pos += k.code == 'e' ? -1 : 1;
                if (hist_pos < hist_n - HIST) hist_pos = hist_n - HIST;
                if (hist_pos < 0) hist_pos = 0;
                if (hist_pos >= hist_n) {
                    hist_pos = hist_n;
                    ui_line_set(&cmd, "");
                } else ui_line_set(&cmd, hist[hist_pos % HIST]);
            }
        } else if (k.code == KEY_ESC) {
            ui_line_set(&cmd, "");
        } else if (k.code == KEY_TAB) {
            act ^= 1;
        } else if (k.code == KEY_UP) {
            p->cur--;
        } else if (k.code == KEY_DOWN) {
            p->cur++;
        } else if (k.code == KEY_PGUP) {
            p->cur -= rows - 1;
        } else if (k.code == KEY_PGDN) {
            p->cur += rows - 1;
        } else if ((k.code == KEY_HOME || k.code == KEY_END) && (cmd_empty || ctrl)) {
            p->cur = k.code == KEY_HOME ? 0 : p->l.n - 1;
        } else if (k.code == KEY_INS) {
            fsx_entry_t *e = cur_entry(p);
            if (e && strcmp(e->name, "..")) e->mark ^= 1;
            p->cur++;
        } else if (cmd_empty && (k.hid == 0x57 || k.hid == 0x56)) {     /* keypad + and - */
            select_mask(k.hid == 0x57);
        } else if (cmd_empty && k.hid == 0x55) {                        /* keypad *: invert */
            for (int i = 0; i < p->l.n; i++)
                if (strcmp(p->l.e[i].name, "..") && !(p->l.e[i].attr & AM_DIR)) p->l.e[i].mark ^= 1;
        } else if (ctrl && k.code >= KEY_F3 && k.code <= KEY_F6) {
            p->sort = (fsx_sort_t)(k.code - KEY_F3);
            reread(p, NULL);
        } else if (ctrl && k.code == 'r') {
            reread_both();
        } else if (ctrl && k.code == 'h') {
            show_hidden = !show_hidden;
            config_save();
            reread_both();
        } else if (alt && KEY_IS_CHAR(k.code)) {
            /* jump to the next name that starts with the letter */
            for (int s = 1; s <= p->l.n; s++) {
                const int i = (p->cur + s) % p->l.n;
                const char *n = p->l.e[i].name;
                const uint32_t c = utf8_next(&n);
                const uint32_t a = c >= 'A' && c <= 'Z' ? c + 32 : c, b = k.code >= 'A' && k.code <= 'Z' ? k.code + 32 : k.code;
                if (a == b) {
                    p->cur = i;
                    break;
                }
            }
        } else if (alt && (k.code == KEY_F1 || k.code == KEY_F2)) {
            drive_menu(k.code == KEY_F2);
        } else if (!ctrl && !alt && k.code == KEY_F1) {
            help();
        } else if (k.code == KEY_F2 || k.code == KEY_F9) {
            pulldown();
        } else if (k.code == KEY_F3) {
            view_current();
        } else if (k.code == KEY_F4) {
            /* the IDE, with the file under the bar (or none, for a directory) */
            fsx_entry_t *e = cur_entry(p);
            char path[FSX_PATH] = "";
            if (e && !(e->attr & AM_DIR)) fsx_join(p->path, e->name, path);
            ide_edit(path[0] ? path : NULL, p->path);
            reread_both();
        } else if (k.code == KEY_F5) {
            copy_move(false);
        } else if (k.code == KEY_F6) {
            copy_move(true);
        } else if (k.code == KEY_F7) {
            make_dir();
        } else if (k.code == KEY_F8 || (k.code == KEY_DEL && cmd_empty)) {
            delete_files();
        } else if (k.code == KEY_F10) {
            quit_menu();
        } else if (ui_line_key(&cmd, &k)) {
            /* the command line took it */
        }
        (void)old_cur;
        fix_cursor(p);
        draw_all();
    }
}
