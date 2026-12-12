/*
 * frank-dev — the IDE (see ide.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The screen: a menu bar (row 0), the desktop with the editor windows, the
 * Messages pane under them when the compiler had something to say, the status
 * line with the function keys (the last row). Every key redraws it all: 80x30
 * cells are cheap.
 */
#include "frank/psram.h"
#include "ide.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cc/cc.h"
#include "cmdr/cmdr.h"
#include "doc.h"
#include "fs/fsx.h"
#include "hl.h"
#include "lang/lang.h"
#include "lua/lua_run.h"
#include "player/uf2.h"
#include "target.h"
#include "pico/stdlib.h"
#include "sys/settings.h"
#include "sys/sys.h"
#include "term/term.h"
#include "ui/ui.h"
#include "util/text.h"
#include "video/vid.h"

/* ---- colours (Turbo Pascal's) ---- */
#define A_MENU    0x70
#define A_MENUHOT 0x74
#define A_DESK    0x17
#define A_FRAME   0x1F
#define A_FRAME_I 0x17
#define A_SEL     0x71
#define A_MSG     0x30
#define A_MSGSEL  0x1F
static const uint8_t hl_attr[HL_COUNT] = {
    [HL_TEXT] = 0x1E, [HL_KEYWORD] = 0x1F, [HL_TYPE] = 0x1F, [HL_PREPROC] = 0x1A,
    [HL_COMMENT] = 0x17, [HL_STRING] = 0x1B, [HL_NUMBER] = 0x1D, [HL_API] = 0x13,
};

/* ---- state ---- */
#define MAXWIN 9
typedef struct {
    doc_t *doc;
    hl_lang_t lang;
    pos_t cur, anchor;
    bool sel;
    int want;              /* the column up and down keep */
    int top, left;         /* the first line and display column shown */
    int x, y, w, h;
    bool zoomed;
} edwin_t;

static edwin_t *wins[MAXWIN];
static int nwin, act = -1;
/* the editor's options are the settings' (sys/settings.h) */
#define tabsize cfg.tab
#define use_tabs cfg.use_tabs
#define autoindent cfg.autoindent
static bool overwrite;
static char *clip;
static int clip_n;
static char find_text[128], repl_text[128];
static bool find_case;
static char run_args[128];
static char project[FSX_PATH];     /* the primary file: a .rsp, or empty */
static char start_dir[FSX_PATH] = "/";
static int noname;

#define MAXMSG 40
typedef struct {
    char file[FSX_PATH];
    int line;               /* 1-based, 0: none */
    char text[100];
} msg_t;
static msg_t msgs[MAXMSG] FRANK_PSRAM_BSS;
static int nmsg, cur_msg;
static bool show_msgs;
#define MSG_H 7

static int W, H;
static bool quit;

/* ---- geometry ---- */
static int desk_y0(void) { return 1; }
static int desk_y1(void) { return H - 2 - (show_msgs ? MSG_H : 0); }   /* the last desktop row */

static void zoom_rect(edwin_t *w) {
    w->x = 0, w->y = desk_y0(), w->w = W, w->h = desk_y1() - desk_y0() + 1;
}

static void fit(edwin_t *w) {
    if (w->zoomed) zoom_rect(w);
    const int y1 = desk_y1();
    if (w->y + w->h - 1 > y1) w->h = y1 - w->y + 1;
    if (w->h < 4) w->h = 4;
    if (w->x + w->w > W) w->w = W - w->x;
    if (w->w < 16) w->w = 16;
}

static edwin_t *A(void) { return act >= 0 ? wins[act] : NULL; }
static int text_w(const edwin_t *w) { return w->w - 2; }
static int text_h(const edwin_t *w) { return w->h - 2; }

/* ---- the highlighter's line states ---- */
static uint8_t state_at(edwin_t *w, int line) {
    doc_t *d = w->doc;
    if (d->hl_valid <= 0) d->l[0].hl = 0, d->hl_valid = 0;
    while (d->hl_valid < line) {
        const int i = d->hl_valid;
        d->l[i + 1].hl = hl_scan(w->lang, d->l[i].s, d->l[i].len, d->l[i].hl);
        d->hl_valid++;
    }
    return d->l[line].hl;
}

/* ---- selection ---- */
static void sel_range(const edwin_t *w, pos_t *a, pos_t *b) {
    if (pos_cmp(w->anchor, w->cur) <= 0) *a = w->anchor, *b = w->cur;
    else *a = w->cur, *b = w->anchor;
}
static bool has_sel(const edwin_t *w) { return w->sel && pos_cmp(w->anchor, w->cur); }

/* ---- drawing ---- */
static uint8_t *cls_buf;
static int cls_cap;

static void draw_line(edwin_t *w, int row, bool active) {
    const int tw = text_w(w), sx = w->x + 1, sy = w->y + 1 + row;
    const int li = w->top + row;
    doc_t *d = w->doc;
    if (li >= d->n) {
        scr_fill(sx, sy, tw, 1, ' ', hl_attr[HL_TEXT]);
        return;
    }
    const line_t *ln = &d->l[li];
    if (ln->len + 1 > cls_cap) {
        cls_cap = ln->len + 64;
        free(cls_buf);
        cls_buf = malloc((size_t)cls_cap);
        if (!cls_buf) { cls_cap = 0; return; }
    }
    hl_line(w->lang, ln->s, ln->len, state_at(w, li), cls_buf);
    pos_t sa = {0, 0}, sb = {0, 0};
    const bool sel = active && has_sel(w);
    if (sel) sel_range(w, &sa, &sb);
    int v = 0, i = 0;
    scr_fill(sx, sy, tw, 1, ' ', hl_attr[HL_TEXT]);
    while (i < ln->len && v < w->left + tw) {
        const pos_t p = {li, i};
        const bool in_sel = sel && pos_cmp(p, sa) >= 0 && pos_cmp(p, sb) < 0;
        const uint8_t a = in_sel ? A_SEL : hl_attr[cls_buf[i]];
        if (ln->s[i] == '\t') {
            const int nv = (v / tabsize + 1) * tabsize;
            for (; v < nv; v++)
                if (v >= w->left && v < w->left + tw) scr_put(sx + v - w->left, sy, ' ', a);
            i++;
            continue;
        }
        uint32_t k = (uint32_t)i;
        const uint32_t cp = utf8_next_n((const uint8_t *)ln->s, (uint32_t)ln->len, &k);
        if (v >= w->left) scr_put(sx + v - w->left, sy, cp < 0x20 ? 0x00B7 : cp, a);
        v++;
        i = (int)k;
    }
    /* a selection that goes on past the line's end shows one cell for its newline */
    if (sel && li >= sa.line && li < sb.line && v >= w->left && v < w->left + tw) scr_put(sx + v - w->left, sy, ' ', A_SEL);
}

static void win_title(const edwin_t *w, char *out, int cap) {
    snprintf(out, (size_t)cap, "%s", w->doc->path[0] ? fsx_name(w->doc->path) : "NONAME.C");
}

static void draw_win(int idx) {
    edwin_t *w = wins[idx];
    const bool active = idx == act;
    fit(w);
    const uint8_t fa = active ? A_FRAME : A_FRAME_I;
    char t[80];
    win_title(w, t, sizeof t);
    ui_frame(w->x, w->y, w->w, w->h, fa, active, t);
    if (active) {
        scr_puts(w->x + 2, w->y, "[■]", fa);                 /* the close box */
        scr_puts(w->x + w->w - 5, w->y, w->zoomed ? "[↕]" : "[↑]", fa);
    }
    char num[12];
    snprintf(num, sizeof num, "%d", idx + 1);
    scr_puts(w->x + w->w - (active ? 7 : 4), w->y, num, fa);
    for (int r = 0; r < text_h(w); r++) draw_line(w, r, active);
    char pos[40];
    snprintf(pos, sizeof pos, " %d:%d ", w->cur.line + 1, doc_vcol(w->doc, w->cur.line, w->cur.col, tabsize) + 1);
    scr_puts(w->x + 4, w->y + w->h - 1, pos, fa);
    if (w->doc->modified) scr_put(w->x + 2, w->y + w->h - 1, '*', fa);
}

static const char *const menus[] = {"~File", "~Edit", "~Search", "~Run", "~Compile", "~Options", "~Window", "~Help"};
#define NMENU 8
static int menu_x[NMENU];

static void draw_menubar(void) {
    scr_fill(0, 0, W, 1, ' ', A_MENU);
    int x = 2;
    for (int i = 0; i < NMENU; i++) {
        menu_x[i] = x;
        scr_put(x, 0, (uint8_t)menus[i][1], A_MENUHOT);
        scr_puts(x + 1, 0, menus[i] + 2, A_MENU);
        x += (int)strlen(menus[i]) + 1;
    }
    if (project[0]) {                   /* the primary file, on the right */
        char t[FSX_PATH + 4];
        snprintf(t, sizeof t, "[%s]", fsx_name(project));
        const int n = utf8_len(t);
        if (x + 2 + n < W) scr_puts(W - 1 - n, 0, t, A_MENU);
    }
}

static void draw_status(void) {
    static const char *const items[][2] = {{"F1", "Help"}, {"F2", "Save"}, {"F3", "Open"}, {"Alt+F9", "Compile"},
                                           {"F9", "Make"}, {"Ctrl+F9", "Run"}, {"Alt+X", "Exit"}};
    scr_fill(0, H - 1, W, 1, ' ', A_MENU);
    int x = 1;
    for (unsigned i = 0; i < sizeof items / sizeof items[0]; i++) {
        x += scr_puts(x, H - 1, items[i][0], A_MENUHOT);
        x += scr_puts(x + 1, H - 1, items[i][1], A_MENU) + 3;
    }
    if (W >= 100) scr_puts(x, H - 1, "F10 Menu", A_MENU), scr_puts(x, H - 1, "F10", A_MENUHOT);
    if (overwrite) scr_puts(W - 7, H - 1, "OVR", A_MENU);
    scr_puts(W - 3, H - 1, kbd_russian() ? "RU" : "EN", kbd_russian() ? A_MENUHOT : A_MENU);
}

/* waiting for a key: the RU/EN switch sends none, so its indicator is redrawn here */
static void ide_idle(void) {
    static unsigned seen;
    if (kbd_layout_changes() == seen) return;
    seen = kbd_layout_changes();
    draw_status();
}

static void draw_msgs(void) {
    if (!show_msgs) return;
    const int y = H - 1 - MSG_H;
    ui_frame(0, y, W, MSG_H, A_MSG, false, "Messages");
    for (int r = 0; r < MSG_H - 2; r++) {
        int k = cur_msg - (MSG_H - 2) / 2 + r;
        if (cur_msg < (MSG_H - 2) / 2) k = r;
        scr_fill(1, y + 1 + r, W - 2, 1, ' ', A_MSG);
        if (k < 0 || k >= nmsg) continue;
        char s[FSX_PATH + 140];
        if (msgs[k].line) snprintf(s, sizeof s, "%s(%d): %s", fsx_name(msgs[k].file), msgs[k].line, msgs[k].text);
        else snprintf(s, sizeof s, "%s", msgs[k].text);
        scr_putsn(2, y + 1 + r, s, W - 4, k == cur_msg ? A_MSGSEL : A_MSG, k == cur_msg);
    }
}

static void place_cursor(void) {
    edwin_t *w = A();
    if (!w) {
        vid_cursor(0, 0, false);
        return;
    }
    const int v = doc_vcol(w->doc, w->cur.line, w->cur.col, tabsize);
    const int sx = w->x + 1 + v - w->left, sy = w->y + 1 + w->cur.line - w->top;
    vid_cursor(sx, sy, sx >= w->x + 1 && sx < w->x + w->w - 1 && sy >= w->y + 1 && sy < w->y + w->h - 1);
}

static void draw(void) {
    W = vid_cols(), H = vid_rows();
    draw_menubar();
    scr_fill(0, desk_y0(), W, H - 2, 0x2591, A_DESK);
    for (int i = 0; i < nwin; i++)
        if (i != act) draw_win(i);
    if (act >= 0) draw_win(act);
    draw_msgs();
    draw_status();
    place_cursor();
}

/* ---- the cursor ---- */
static void ensure_visible(edwin_t *w) {
    const int th = text_h(w), tw = text_w(w);
    if (w->cur.line < w->top) w->top = w->cur.line;
    if (w->cur.line >= w->top + th) w->top = w->cur.line - th + 1;
    const int v = doc_vcol(w->doc, w->cur.line, w->cur.col, tabsize);
    if (v < w->left) w->left = v;
    if (v >= w->left + tw) w->left = v - tw + 1;
    if (w->top < 0) w->top = 0;
}

static void set_cur(edwin_t *w, pos_t p, bool keep_want) {
    w->cur = doc_clamp(w->doc, p);
    if (!keep_want) w->want = doc_vcol(w->doc, w->cur.line, w->cur.col, tabsize);
    ensure_visible(w);
}

static void goto_line(edwin_t *w, int line) {
    pos_t p = {line, 0};
    w->sel = false;
    set_cur(w, p, false);
    const int th = text_h(w);
    if (w->cur.line < w->top || w->cur.line >= w->top + th) w->top = w->cur.line - th / 2;
    if (w->top < 0) w->top = 0;
}

static bool is_word(const char *s, int i) {
    const char c = s[i];
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || ((uint8_t)c & 0x80);
}

static pos_t word_left(const doc_t *d, pos_t p) {
    if (p.col == 0) return doc_left(d, p);
    const char *s = d->l[p.line].s;
    while (p.col > 0 && !is_word(s, p.col - 1)) p.col--;
    while (p.col > 0 && is_word(s, p.col - 1)) p.col--;
    return doc_clamp(d, p);
}

static pos_t word_right(const doc_t *d, pos_t p) {
    const int len = d->l[p.line].len;
    if (p.col >= len) return doc_right(d, p);
    const char *s = d->l[p.line].s;
    while (p.col < len && is_word(s, p.col)) p.col++;
    while (p.col < len && !is_word(s, p.col)) p.col++;
    return p;
}

/* ---- editing ---- */
static void delete_sel(edwin_t *w) {
    pos_t a, b;
    sel_range(w, &a, &b);
    doc_delete(w->doc, a, b, false);
    w->sel = false;
    set_cur(w, a, false);
}

static void insert_text(edwin_t *w, const char *t, int n, bool typing) {
    if (has_sel(w)) delete_sel(w);
    w->sel = false;
    set_cur(w, doc_insert(w->doc, w->cur, t, n, typing), false);
}

static void copy_sel(edwin_t *w) {
    if (!has_sel(w)) return;
    pos_t a, b;
    sel_range(w, &a, &b);
    free(clip);
    clip = doc_text(w->doc, a, b, &clip_n);
}

static void indent_lines(edwin_t *w, bool out) {
    pos_t a = w->cur, b = w->cur;
    if (has_sel(w)) sel_range(w, &a, &b);
    int last = b.line;
    if (has_sel(w) && b.col == 0 && b.line > a.line) last--;
    doc_break(w->doc);
    for (int i = a.line; i <= last; i++) {
        if (out) {
            const char *s = w->doc->l[i].s;
            int n = 0;
            if (s[0] == '\t') n = 1;
            else
                while (n < tabsize && s[n] == ' ') n++;
            if (n) doc_delete(w->doc, (pos_t){i, 0}, (pos_t){i, n}, true);
        } else if (w->doc->l[i].len) {
            char sp[16];
            const int n = use_tabs ? 1 : tabsize;
            memset(sp, use_tabs ? '\t' : ' ', (size_t)n);
            doc_insert(w->doc, (pos_t){i, 0}, sp, n, true);
        }
    }
    doc_break(w->doc);
    if (has_sel(w)) {
        w->anchor = doc_clamp(w->doc, (pos_t){a.line, 0});
        w->cur = doc_clamp(w->doc, (pos_t){b.line, has_sel(w) && b.col == 0 ? 0 : w->doc->l[b.line].len});
    }
    set_cur(w, w->cur, false);
}

/* ---- documents and windows ---- */
static int find_win(const char *path) {
    for (int i = 0; i < nwin; i++)
        if (!strcmp(wins[i]->doc->path, path)) return i;
    return -1;
}

static int open_win(const char *path) {
    if (path && path[0]) {
        const int i = find_win(path);
        if (i >= 0) return act = i;
    }
    if (nwin == MAXWIN) {
        ui_msg(&UI_ERROR, "Open", "Nine windows are open already.\nClose one (Alt+F3) first.", "OK");
        return -1;
    }
    edwin_t *w = calloc(1, sizeof *w);
    doc_t *d = w ? doc_new() : NULL;
    if (!d) {
        free(w);
        ui_msg(&UI_ERROR, "Open", "Not enough memory", "OK");
        return -1;
    }
    w->doc = d;
    if (path && path[0]) {
        if (fsx_exists(path)) {
            if (!doc_load(d, path)) ui_msg(&UI_ERROR, "Open", "Cannot read the file", "OK");
        } else {
            strncpy(d->path, path, sizeof d->path - 1);     /* a new file, written by Save */
        }
    } else {
        noname++;
    }
    w->lang = hl_lang_of(d->path[0] ? d->path : "x.c");
    w->zoomed = true;
    zoom_rect(w);
    wins[nwin] = w;
    return act = nwin++;
}

static bool save_as(edwin_t *w) {
    char path[FSX_PATH];
    strncpy(path, w->doc->path[0] ? w->doc->path : start_dir, sizeof path - 1);
    path[sizeof path - 1] = 0;
    if (!ui_file_dialog("Save File As", path, sizeof path, true)) return false;
    if (fsx_exists(path) && strcmp(path, w->doc->path) &&
        ui_msg(&UI_ERROR, "Save As", "The file exists. Replace it?", "Yes|No") != 0)
        return false;
    if (!doc_save(w->doc, path)) {
        ui_msg(&UI_ERROR, "Save As", "Cannot write the file", "OK");
        return false;
    }
    w->lang = hl_lang_of(path);
    w->doc->hl_valid = 0;
    return true;
}

static bool save(edwin_t *w) {
    if (!w->doc->path[0]) return save_as(w);
    if (!doc_save(w->doc, w->doc->path)) {
        ui_msg(&UI_ERROR, "Save", "Cannot write the file", "OK");
        return false;
    }
    return true;
}

/* a modified document: saved, dropped or kept open (false: cancel) */
static bool may_close(edwin_t *w) {
    if (!w->doc->modified) return true;
    char t[80], m[160];
    win_title(w, t, sizeof t);
    snprintf(m, sizeof m, "%s has changed.\nSave it?", t);
    const int a = ui_msg(&UI_DIALOG, "Information", m, "Yes|No|Cancel");
    if (a == 0) return save(w);
    return a == 1;
}

static void drop_win(int i) {
    doc_free(wins[i]->doc);
    free(wins[i]);
    memmove(&wins[i], &wins[i + 1], (size_t)(nwin - i - 1) * sizeof wins[0]);
    nwin--;
    if (act >= nwin) act = nwin - 1;
}

static void close_win(int i) {
    if (i < 0 || i >= nwin || !may_close(wins[i])) return;
    doc_free(wins[i]->doc);
    free(wins[i]);
    memmove(&wins[i], &wins[i + 1], (size_t)(nwin - i - 1) * sizeof wins[0]);
    nwin--;
    if (act >= nwin) act = nwin - 1;
}

static void tile(void) {
    if (!nwin) return;
    const int y0 = desk_y0(), dh = desk_y1() - y0 + 1;
    const int cols = nwin > 3 ? 2 : 1, rows = (nwin + cols - 1) / cols;
    for (int i = 0; i < nwin; i++) {
        edwin_t *w = wins[i];
        const int c = i % cols, r = i / cols;
        w->zoomed = false;
        w->x = c * W / cols, w->w = (c + 1) * W / cols - w->x;
        w->y = y0 + r * dh / rows, w->h = y0 + (r + 1) * dh / rows - w->y;
        ensure_visible(w);
    }
}

static void cascade(void) {
    const int y0 = desk_y0(), dh = desk_y1() - y0 + 1;
    for (int i = 0; i < nwin; i++) {
        edwin_t *w = wins[i];
        w->zoomed = false;
        w->x = i, w->y = y0 + i, w->w = W - i, w->h = dh - i;
        ensure_visible(w);
    }
}

/* ---- find and replace ---- */
static int find_in(const char *s, int len, int from, const char *t, int tn) {
    for (int i = from; i + tn <= len; i++)
        if (find_case ? !memcmp(s + i, t, (size_t)tn) : !strncasecmp(s + i, t, (size_t)tn)) return i;
    return -1;
}

/* the next match from the cursor on (wrapping round once); false: none */
static bool find_next(edwin_t *w) {
    const int tn = (int)strlen(find_text);
    if (!tn) return false;
    doc_t *d = w->doc;
    pos_t from = w->cur;
    if (has_sel(w)) {
        pos_t a, b;
        sel_range(w, &a, &b);
        from = b;
    }
    for (int k = 0; k <= d->n; k++) {
        const int li = (from.line + k) % d->n;
        const int start = k == 0 ? from.col : 0;
        const int at = find_in(d->l[li].s, d->l[li].len, start, find_text, tn);
        if (at >= 0) {
            w->anchor = (pos_t){li, at};
            w->sel = true;
            set_cur(w, (pos_t){li, at + tn}, false);
            const int th = text_h(w);
            if (li < w->top || li >= w->top + th) w->top = li - th / 2 < 0 ? 0 : li - th / 2;
            return true;
        }
    }
    return false;
}

static void cmd_find(edwin_t *w) {
    if (has_sel(w) && w->anchor.line == w->cur.line) {        /* the selection is what to find */
        pos_t a, b;
        sel_range(w, &a, &b);
        int n;
        char *t = doc_text(w->doc, a, b, &n);
        if (t && n < (int)sizeof find_text) strcpy(find_text, t);
        free(t);
    }
    if (!ui_input("Find", "Text to find:", find_text, sizeof find_text) || !find_text[0]) return;
    find_case = ui_msg(&UI_DIALOG, "Find", "Case sensitive?", "No|Yes") == 1;
    if (!find_next(w)) ui_msg(&UI_DIALOG, "Find", "Search string not found.", "OK");
}

static void cmd_replace(edwin_t *w) {
    if (!ui_input("Replace", "Text to find:", find_text, sizeof find_text) || !find_text[0]) return;
    if (!ui_input("Replace", "New text:", repl_text, sizeof repl_text)) return;
    find_case = ui_msg(&UI_DIALOG, "Replace", "Case sensitive?", "No|Yes") == 1;
    int count = 0;
    bool all = false;
    const pos_t start = w->cur;
    bool wrapped = false;
    doc_break(w->doc);
    for (;;) {
        const pos_t from = w->cur;                  /* the search goes on from the cursor */
        if (!find_next(w)) break;
        /* once the search has wrapped past the end, stop at the starting point */
        if (pos_cmp(w->anchor, from) < 0) wrapped = true;
        if (wrapped && pos_cmp(w->anchor, start) >= 0) break;
        int a = 0;
        if (!all) {
            draw();
            a = ui_msg(&UI_DIALOG, "Replace", "Replace this occurrence?", "Yes|No|All|Stop");
            if (a == 3 || a < 0) break;
            if (a == 2) all = true, a = 0;
        }
        if (a == 0) {
            pos_t s, e;
            sel_range(w, &s, &e);
            doc_delete(w->doc, s, e, true);
            const pos_t end = doc_insert(w->doc, s, repl_text, (int)strlen(repl_text), true);
            w->sel = false;
            set_cur(w, end, false);
            count++;
        }
        if (count > 100000) break;
    }
    doc_break(w->doc);
    w->sel = false;
    draw();
    char m[64];
    snprintf(m, sizeof m, "%d replaced", count);
    ui_msg(&UI_DIALOG, "Replace", m, "OK");
}

/* ---- compile and run ---- */
static char capbuf[4096];

static void parse_messages(void) {
    nmsg = 0, cur_msg = 0;
    for (char *p = capbuf; *p && nmsg < MAXMSG;) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        if (*p) {
            msg_t *m = &msgs[nmsg++];
            memset(m, 0, sizeof *m);
            /* "path:line: error: text" or "tcc: error: text" */
            char *c = p;
            while ((c = strchr(c, ':')) != NULL) {
                char *e;
                const long ln = strtol(c + 1, &e, 10);
                if (e != c + 1 && *e == ':') {
                    *c = 0;
                    strncpy(m->file, p, sizeof m->file - 1);
                    m->line = (int)ln;
                    const char *t = e + 1;
                    while (*t == ' ') t++;
                    strncpy(m->text, t, sizeof m->text - 1);
                    break;
                }
                c++;
            }
            if (!m->line) strncpy(m->text, p, sizeof m->text - 1);
        }
        if (!nl) break;
        p = nl + 1;
    }
}

static void goto_msg(int k) {
    if (k < 0 || k >= nmsg) return;
    cur_msg = k;
    const msg_t *m = &msgs[k];
    if (!m->line || !m->file[0]) return;
    char path[FSX_PATH];
    fsx_join("/", m->file, path);
    const int i = open_win(path);
    if (i < 0) return;
    goto_line(wins[i], m->line - 1);
}

static bool save_all(void) {
    for (int i = 0; i < nwin; i++)
        if (wins[i]->doc->modified && !save(wins[i])) return false;
    return true;
}

static void user_screen_on(void) { cmdr_user_enter(); }

static bool is_rsp(const char *path) {
    const char *d = strrchr(path, '.');
    return d && !strcasecmp(d, ".rsp");
}

static bool is_lua(const char *path) {
    const char *d = strrchr(path, '.');
    return d && !strcasecmp(d, ".lua");
}

/* a Lua script: run (kind 0) or checked (1); errors to the Messages pane */
static void build_lua(edwin_t *w, int kind) {
    char dir[FSX_PATH], path[FSX_PATH];
    strcpy(path, w->doc->path);
    strcpy(dir, path);
    fsx_parent(dir);
    show_msgs = false;
    nmsg = 0;
    int r;
    const uint32_t t0 = time_us_32();
    if (kind == 0) {
        char args[sizeof run_args];
        strcpy(args, run_args);
        char *argv[16];
        int argc = 0;
        argv[argc++] = path;
        for (char *t = strtok(args, " "); t && argc < 15; t = strtok(NULL, " ")) argv[argc++] = t;
        argv[argc] = NULL;
        vid_cursor(0, 0, false);
        cc_on_start(user_screen_on);
        r = lua_run(dir, argc, argv);
        cc_on_start(NULL);
        const uint32_t us = time_us_32() - t0;
        term_attr(0x08);
        term_printf("\n[exit: %d, %lu.%03lu s]  press a key", r, (unsigned long)(us / 1000000), (unsigned long)(us / 1000 % 1000));
        term_attr(0x07);
        kbd_key_t k;
        while (kbd_get(&k)) {}
        sys_key(&k, -1);
        term_putc('\n');
        cmdr_user_leave();
    } else {
        r = lua_check(dir, path);
    }
    snprintf(capbuf, sizeof capbuf, "%s", lua_last_error());
    parse_messages();
    if (nmsg) {
        show_msgs = true;
        for (int i = 0; i < nwin; i++) fit(wins[i]);
        goto_msg(0);
    } else if (kind == 1) {
        ui_msg(&UI_DIALOG, "Compile", r ? "Lua: it does not compile" : "Lua: no errors", "OK");
    }
}

/* a script of a language on the card (lang/lang.h): run, its error to the Messages pane */
static void build_lang(edwin_t *w, const lang_t *l) {
    char dir[FSX_PATH], path[FSX_PATH];
    strcpy(path, w->doc->path);
    strcpy(dir, path);
    fsx_parent(dir);
    show_msgs = false;
    nmsg = 0;
    char args[sizeof run_args];
    strcpy(args, run_args);
    char *argv[16];
    int argc = 0;
    argv[argc++] = path;
    for (char *t = strtok(args, " "); t && argc < 15; t = strtok(NULL, " ")) argv[argc++] = t;
    argv[argc] = NULL;
    vid_cursor(0, 0, false);
    cmdr_user_enter();
    const uint32_t t0 = time_us_32();
    const int r = lang_run(l, dir, argc, argv);
    const uint32_t us = time_us_32() - t0;
    term_attr(0x08);
    term_printf("\n[%s: %d, %lu.%03lu s]  press a key", l->id, r, (unsigned long)(us / 1000000), (unsigned long)(us / 1000 % 1000));
    term_attr(0x07);
    kbd_key_t k;
    while (kbd_get(&k)) {}
    sys_key(&k, -1);
    term_putc('\n');
    cmdr_user_leave();
    snprintf(capbuf, sizeof capbuf, "%s", lang_last_error());
    parse_messages();
    if (nmsg) {
        show_msgs = true;
        for (int i = 0; i < nwin; i++) fit(wins[i]);
        goto_msg(0);
    }
}

static bool current_c(edwin_t *w, char *dir) {
    if (!w) return false;
    if (!w->doc->path[0] && !save_as(w)) return false;
    const char *d = strrchr(w->doc->path, '.');
    if (!d || strcasecmp(d, ".c")) {
        ui_msg(&UI_ERROR, "Compile", "Only C sources (.c) compile; a project (.rsp) runs and makes.", "OK");
        return false;
    }
    strcpy(dir, w->doc->path);
    fsx_parent(dir);
    return true;
}

/* "Make firmware": the UF2's progress */
static void uf2_progress(uint32_t done, uint32_t total, void *ctx) {
    char l2[32];
    snprintf(l2, sizeof l2, "%lu%%", (unsigned long)(total ? (uint64_t)done * 100 / total : 0));
    ui_progress_show(ctx, "Writing the firmware...", l2, total ? (int)((uint64_t)done * 1000 / total) : 0);
}

/* kind: 0 run, 1 compile (.o), 2 make (.elf), 3 make firmware (.uf2: src/player) */
static void build(int kind) {
    edwin_t *w = A();
    if (w && w->doc->path[0] && is_lua(w->doc->path) && kind != 3) {
        if (!save_all()) return;
        if (kind == 2) {
            ui_msg(&UI_DIALOG, "Make", "A Lua script runs as it is: Ctrl+F9.", "OK");
            return;
        }
        build_lua(w, kind);
        return;
    }
    const lang_t *lg = w && w->doc->path[0] ? lang_by_path(w->doc->path) : NULL;
    if (lg) {
        if (!save_all()) return;
        if (kind == 0) build_lang(w, lg);
        else {
            char m[120];
            snprintf(m, sizeof m, "%s runs as it is: Ctrl+F9.", lg->name);
            ui_msg(&UI_DIALOG, kind == 3 ? "Make firmware" : kind == 1 ? "Compile" : "Make", m, "OK");
        }
        return;
    }
    char dir[FSX_PATH], path[FSX_PATH], out[FSX_PATH];
    /* the project: the window's own .rsp, or the primary file (not for Alt+F9: one file) */
    const char *rsp = NULL;
    const bool lua_uf2 = kind == 3 && w && w->doc->path[0] && is_lua(w->doc->path);   /* the Lua player's */
    if (w && w->doc->path[0] && is_rsp(w->doc->path)) rsp = w->doc->path;
    else if (project[0] && kind != 1 && !lua_uf2) rsp = project;
    if (!save_all()) return;
    if (rsp) {
        if (kind == 1) {
            ui_msg(&UI_ERROR, "Compile", "Compile takes one C source; a project runs (Ctrl+F9) or makes (F9).", "OK");
            return;
        }
        strcpy(path, rsp);
        strcpy(dir, rsp);
        fsx_parent(dir);
    } else if (lua_uf2) {
        strcpy(path, w->doc->path);
        strcpy(dir, path);
        fsx_parent(dir);
    } else {
        if (!current_c(w, dir)) return;
        strcpy(path, w->doc->path);
    }
    strcpy(out, path);
    strcpy(strrchr(out, '.'), kind == 1 ? ".o" : kind == 3 ? ".uf2" : ".elf");
    /* a firmware: for which board (another's named after it: game-m1-vga.uf2) */
    uf2_target_t target;
    uf2_board_t tboard;
    if (kind == 3) {
        if (!target_dialog(&target, &tboard)) return;
        if (target.id[0]) {
            char *dot = strrchr(out, '.');
            snprintf(dot, (size_t)(out + sizeof out - dot), "-%s.uf2", target.id);
            for (char *c = dot; *c; c++)
                if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
        }
    }
    const char *uf2_why = NULL;
    char uf2_info[200] = "";
    show_msgs = false;
    nmsg = 0;
    cc_capture_begin(capbuf, sizeof capbuf);
    int r;
    uint32_t t0 = time_us_32();
    if (kind == 0) {
        char args[sizeof run_args];
        strcpy(args, run_args);
        char *argv[16];
        int argc = 0;
        argv[argc++] = path;
        for (char *t = strtok(args, " "); t && argc < 15; t = strtok(NULL, " ")) argv[argc++] = t;
        argv[argc] = NULL;
        vid_cursor(0, 0, false);
        cc_on_start(user_screen_on);
        r = rsp ? cc_run_project(dir, path, argc - 1, argv + 1) : cc_run(dir, argc, argv);
        cc_on_start(NULL);
    } else if (kind == 3) {
        ui_progress_t pg;
        ui_progress_open(&pg, "Make firmware");
        ui_progress_show(&pg, "Compiling...", fsx_name(path), 0);
        uf2_why = uf2_make(path, out, &target, uf2_progress, &pg, uf2_info, sizeof uf2_info);
        ui_progress_close(&pg);
        r = uf2_why ? 1 : 0;
    } else if (rsp) {
        r = cc_make_project(dir, path, out);
    } else {
        char *argv[] = {"tcc", kind == 1 ? "-c" : "-o", kind == 1 ? path : out, kind == 1 ? "-o" : path,
                        kind == 1 ? out : NULL, NULL};
        r = cc_tcc(dir, kind == 1 ? 5 : 4, argv);
    }
    const uint32_t us = time_us_32() - t0;
    cc_capture_end();
    if (kind == 0 && cc_program_started()) {
        term_attr(0x08);
        term_printf("\n[exit: %d, %lu.%03lu s]  press a key", r, (unsigned long)(us / 1000000), (unsigned long)(us / 1000 % 1000));
        term_attr(0x07);
        kbd_key_t k;
        while (kbd_get(&k)) {}
        sys_key(&k, -1);
        term_putc('\n');
        cmdr_user_leave();
    }
    parse_messages();
    if (nmsg) {
        show_msgs = true;
        for (int i = 0; i < nwin; i++) fit(wins[i]);
        goto_msg(0);
    } else if (kind == 3) {
        FILINFO fi;
        char m[FSX_PATH + 160];
        if (uf2_why) {
            ui_msg(&UI_ERROR, "Make firmware", uf2_why, "OK");
        } else if (target.id[0]) {   /* another board's: to be written to it */
            snprintf(m, sizeof m,
                     "%s: %lu KB, a firmware for\n%s, %s,\nCPU %u MHz, PSRAM %u MHz, flash %u MHz%s%s.\n\n"
                     "Write it to that board: its BOOTSEL drive, or picotool.",
                     fsx_name(out), f_stat(out, &fi) == FR_OK ? (unsigned long)(fi.fsize / 1024) : 0ul, tboard.name,
                     tboard.video_name, target.cpu_mhz, target.psram_mhz, target.flash_mhz,
                     uf2_info[0] ? "\nwith " : "", uf2_info);
            ui_msg(&UI_DIALOG, "Make firmware", m, "OK");
        } else {
            snprintf(m, sizeof m,
                     "%s: %lu KB, a firmware of its own%s%s.\n\n"
                     "Launch writes it into the flash and starts it; frank-dev\n"
                     "stays, and a key in its countdown at power-on brings it back.",
                     fsx_name(out), f_stat(out, &fi) == FR_OK ? (unsigned long)(fi.fsize / 1024) : 0ul,
                     uf2_info[0] ? "\nwith " : "", uf2_info);
            if (ui_msg(&UI_DIALOG, "Make firmware", m, "Launch|OK") == 0) {
                cmdr_launch_uf2_now(out);
            }
        }
    } else if (kind != 0) {
        FILINFO fi;
        char m[FSX_PATH + 64];
        if (!r && f_stat(out, &fi) == FR_OK) snprintf(m, sizeof m, "%s: %lu bytes", fsx_name(out), (unsigned long)fi.fsize);
        else snprintf(m, sizeof m, "tcc: %d", r);
        ui_msg(&UI_DIALOG, kind == 1 ? "Compile" : "Make", m, "OK");
    }
}

static void show_user_screen(void) {
    cmdr_user_enter();
    vid_cursor(0, 0, false);
    kbd_key_t k;
    sys_key(&k, -1);
    cmdr_user_leave();
}

/* ---- menus ---- */
enum {
    C_NONE, C_NEW, C_OPEN, C_SAVE, C_SAVEAS, C_SAVEALL, C_CLOSE, C_EXIT,
    C_UNDO, C_REDO, C_CUT, C_COPY, C_PASTE, C_CLEAR, C_SELALL,
    C_FIND, C_REPLACE, C_AGAIN, C_GOTO,
    C_RUN, C_ARGS, C_USER, C_COMPILE, C_MAKE, C_UF2, C_PRIMARY, C_NOPRIMARY, C_NEXTMSG, C_PREVMSG, C_MSGS,
    C_TABS, C_TABCHAR, C_INDENT, C_RES,
    C_TILE, C_CASCADE, C_ZOOM, C_NEXT, C_PREV, C_LIST, C_CLOSEWIN,
    C_KEYS, C_ABOUT,
};

static const char *const menu_items[NMENU] = {
    "~New|~Open...\tF3|~Save\tF2|Save ~as...|Save a~ll|-|~Close\tAlt+F3|E~xit\tAlt+X",
    "~Undo\tCtrl+Z|~Redo\tCtrl+Sh+Z|-|Cu~t\tCtrl+X|~Copy\tCtrl+C|~Paste\tCtrl+V|C~lear\tDel|-|Select ~all\tCtrl+A",
    "~Find...\tCtrl+F|~Replace...\tCtrl+H|~Search again\tCtrl+L|-|~Go to line...\tCtrl+G",
    "~Run\tCtrl+F9|~Arguments...|~User screen\tAlt+F5",
    "~Compile\tAlt+F9|~Make\tF9|Make ~firmware (UF2)|-|P~rimary file...|C~lear primary file|-|~Next message\tAlt+F8|~Previous message\tAlt+F7|~Messages on/off",
    "~Tab size...|Tab ~character on/off|Auto ~indent on/off|-|~Screen 640x480/800x600",
    "~Tile|C~ascade|-|~Zoom\tF5|~Next\tF6|~Previous\tSh+F6|~List...\tAlt+0|-|~Close\tAlt+F3",
    "~Keys...\tF1|~About...",
};
static const int menu_cmds[NMENU][10] = {
    {C_NEW, C_OPEN, C_SAVE, C_SAVEAS, C_SAVEALL, C_NONE, C_CLOSE, C_EXIT},
    {C_UNDO, C_REDO, C_NONE, C_CUT, C_COPY, C_PASTE, C_CLEAR, C_NONE, C_SELALL},
    {C_FIND, C_REPLACE, C_AGAIN, C_NONE, C_GOTO},
    {C_RUN, C_ARGS, C_USER},
    {C_COMPILE, C_MAKE, C_UF2, C_NONE, C_PRIMARY, C_NOPRIMARY, C_NONE, C_NEXTMSG, C_PREVMSG, C_MSGS},
    {C_TABS, C_TABCHAR, C_INDENT, C_NONE, C_RES},
    {C_TILE, C_CASCADE, C_NONE, C_ZOOM, C_NEXT, C_PREV, C_LIST, C_NONE, C_CLOSEWIN},
    {C_KEYS, C_ABOUT},
};

static int menu_bar(int m) {
    for (;;) {
        draw();
        scr_put(menu_x[m] - 1, 0, ' ', 0x20);
        scr_put(menu_x[m], 0, (uint8_t)menus[m][1], 0x24);
        scr_puts(menu_x[m] + 1, 0, menus[m] + 2, 0x20);
        scr_put(menu_x[m] + (int)strlen(menus[m]) - 1, 0, ' ', 0x20);
        const int s = ui_menu(NULL, menu_items[m], menu_x[m] - 2, 1, 0);
        if (s == UI_MENU_LEFT) m = (m + NMENU - 1) % NMENU;
        else if (s == UI_MENU_RIGHT) m = (m + 1) % NMENU;
        else return s < 0 ? C_NONE : menu_cmds[m][s];
    }
}

static void help_keys(void) {
    ui_msg(&UI_DIALOG, "Keys",
           "F2 save  F3 open  Alt+F3 close  F5 zoom  F6 next window  Alt+1..9 window\n"
           "Ctrl+F9 run  Alt+F9 compile  F9 make  Alt+F5 user screen  Alt+F8 next error\n"
           "Shift+arrows select   Ctrl+C/X/V (Ctrl+Ins, Shift+Del, Shift+Ins) clipboard\n"
           "Ctrl+Z undo  Ctrl+Shift+Z redo  Ctrl+Y delete line  Ctrl+A select all\n"
           "Tab/Shift+Tab indent  Ctrl+arrows by word  Ctrl+Home/End top/bottom  Ins overwrite\n"
           "Ctrl+F find  Ctrl+H replace  Ctrl+L again  Ctrl+G go to line\n"
           "F10 or Alt+letter: the menus   Alt+X: back to the commander",
           "OK");
}

static void command(int c) {
    edwin_t *w = A();
    switch (c) {
        case C_NEW: open_win(NULL); break;
        case C_OPEN: {
            char path[FSX_PATH];
            strncpy(path, w && w->doc->path[0] ? w->doc->path : start_dir, sizeof path - 1);
            path[sizeof path - 1] = 0;
            if (ui_file_dialog("Open a File", path, sizeof path, false)) open_win(path);
            break;
        }
        case C_SAVE: if (w) save(w); break;
        case C_SAVEAS: if (w) save_as(w); break;
        case C_SAVEALL: save_all(); break;
        case C_CLOSE: case C_CLOSEWIN: close_win(act); break;
        case C_EXIT: quit = true; break;
        case C_UNDO: case C_REDO:
            if (w) {
                pos_t at;
                if (c == C_UNDO ? doc_undo(w->doc, &at) : doc_redo(w->doc, &at)) w->sel = false, set_cur(w, at, false);
            }
            break;
        case C_CUT: if (w && has_sel(w)) copy_sel(w), delete_sel(w); break;
        case C_COPY: if (w) copy_sel(w); break;
        case C_PASTE: if (w && clip) doc_break(w->doc), insert_text(w, clip, clip_n, false); break;
        case C_CLEAR: if (w && has_sel(w)) delete_sel(w); break;
        case C_SELALL:
            if (w) {
                w->anchor = (pos_t){0, 0};
                w->sel = true;
                set_cur(w, (pos_t){w->doc->n - 1, w->doc->l[w->doc->n - 1].len}, false);
            }
            break;
        case C_FIND: if (w) cmd_find(w); break;
        case C_REPLACE: if (w) cmd_replace(w); break;
        case C_AGAIN:
            if (w && !find_next(w)) ui_msg(&UI_DIALOG, "Find", "Search string not found.", "OK");
            break;
        case C_GOTO:
            if (w) {
                char n[16] = "";
                if (ui_input("Go to line", "Line number:", n, sizeof n) && atoi(n) > 0) goto_line(w, atoi(n) - 1);
            }
            break;
        case C_RUN: build(0); break;
        case C_ARGS: ui_input("Arguments", "Arguments for the program:", run_args, sizeof run_args); break;
        case C_USER: show_user_screen(); break;
        case C_COMPILE: build(1); break;
        case C_MAKE: build(2); break;
        case C_UF2: build(3); break;
        case C_PRIMARY: {
            char p[FSX_PATH];
            strcpy(p, project[0] ? project : start_dir);
            if (ui_file_dialog("Primary File (.rsp)", p, sizeof p, false)) {
                if (is_rsp(p)) strcpy(project, p);
                else ui_msg(&UI_ERROR, "Primary file", "A project is a response file (.rsp).", "OK");
            }
            break;
        }
        case C_NOPRIMARY: project[0] = 0; break;
        case C_NEXTMSG: if (nmsg) goto_msg(cur_msg + 1 < nmsg ? cur_msg + 1 : cur_msg); break;
        case C_PREVMSG: if (nmsg) goto_msg(cur_msg > 0 ? cur_msg - 1 : 0); break;
        case C_MSGS: show_msgs = !show_msgs && nmsg; break;
        case C_TABS: {
            char n[8];
            snprintf(n, sizeof n, "%d", tabsize);
            if (ui_input("Tab size", "Spaces a tab stands for (1..16):", n, sizeof n) && atoi(n) >= 1 && atoi(n) <= 16)
                tabsize = atoi(n), config_save();
            break;
        }
        case C_TABCHAR:
            use_tabs = !use_tabs;
            config_save();
            ui_msg(&UI_DIALOG, "Options", use_tabs ? "Tab inserts a tab character" : "Tab inserts spaces", "OK");
            break;
        case C_INDENT:
            autoindent = !autoindent;
            config_save();
            ui_msg(&UI_DIALOG, "Options", autoindent ? "Auto indent on" : "Auto indent off", "OK");
            break;
        case C_RES:
            sys_request_res(vid_res() == VID_800x600 ? VID_640x480 : VID_800x600);
            sys_poll();
            W = vid_cols(), H = vid_rows();
            for (int i = 0; i < nwin; i++) fit(wins[i]);
            break;
        case C_TILE: tile(); break;
        case C_CASCADE: cascade(); break;
        case C_ZOOM: if (w) w->zoomed = !w->zoomed, fit(w), ensure_visible(w); break;
        case C_NEXT: if (nwin) act = (act + 1) % nwin; break;
        case C_PREV: if (nwin) act = (act + nwin - 1) % nwin; break;
        case C_LIST: {
            if (!nwin) break;
            char items[MAXWIN * 70] = "";
            for (int i = 0; i < nwin; i++) {
                char t[64];
                win_title(wins[i], t, sizeof t);
                snprintf(items + strlen(items), sizeof items - strlen(items), "%s~%d %s%s", i ? "|" : "", i + 1, t,
                         wins[i]->doc->modified ? " *" : "");
            }
            const int s = ui_menu("Windows", items, -1, -1, act);
            if (s >= 0) act = s;
            break;
        }
        case C_KEYS: help_keys(); break;
        case C_ABOUT:
            ui_msg(&UI_DIALOG, "About",
                   "frank-dev " FW_VERSION "\nthe IDE: C on the board with TinyCC\n(c) 2026 Mikhail Matveev", "OK");
            break;
        default: break;
    }
}

/* ---- keys ---- */
static void key(const kbd_key_t *k) {
    edwin_t *w = A();
    const bool ctrl = k->mods & KMOD_CTRL, alt = k->mods & KMOD_ALT, shift = k->mods & KMOD_SHIFT;
    const uint32_t c = k->code;

    /* the IDE's own keys */
    if (c == KEY_F10) return command(menu_bar(0));
    if (alt && KEY_IS_CHAR(c)) {
        static const char hot[] = "fesrcowh";
        const char *m = strchr(hot, (int)(c | 0x20));
        if (m && c < 0x80) return command(menu_bar((int)(m - hot)));
        if (c == 'x') return command(C_EXIT);
        if (c >= '1' && c <= '9' && (int)(c - '1') < nwin) { act = (int)(c - '1'); return; }
        if (c == '0') return command(C_LIST);
    }
    if (c == KEY_F1) return command(C_KEYS);
    if (c == KEY_F2) return command(C_SAVE);
    if (c == KEY_F3 && !ctrl && !alt) return command(C_OPEN);
    if (c == KEY_F3 && alt) return command(C_CLOSE);
    if (c == KEY_F5 && alt) return command(C_USER);
    if (c == KEY_F5) return command(C_ZOOM);
    if (c == KEY_F6) return command(shift ? C_PREV : C_NEXT);
    if (c == KEY_F9 && ctrl) return command(C_RUN);
    if (c == KEY_F9 && alt) return command(C_COMPILE);
    if (c == KEY_F9) return command(C_MAKE);
    if (c == KEY_F8) return command(alt || !shift ? C_NEXTMSG : C_PREVMSG);
    if (c == KEY_F7 && alt) return command(C_PREVMSG);
    if (c == KEY_ESC && show_msgs) { show_msgs = false; return; }
    if (!w) {
        if (c == KEY_ENTER || (ctrl && c == 'n')) command(C_NEW);
        return;
    }
    if (ctrl && !alt) {
        switch (c) {
            case 'z': return command(shift ? C_REDO : C_UNDO);
            case 'x': return command(C_CUT);
            case 'c': return command(C_COPY);
            case 'v': return command(C_PASTE);
            case 'a': return command(C_SELALL);
            case 'f': return command(C_FIND);
            case 'h': return command(C_REPLACE);
            case 'l': return command(C_AGAIN);
            case 'g': return command(C_GOTO);
            case 's': return command(C_SAVE);
            case 'o': return command(C_OPEN);
            case 'n': return command(C_NEW);
            case 'y': {                                          /* the line goes */
                doc_t *d = w->doc;
                const pos_t a = {w->cur.line, 0};
                const pos_t b = w->cur.line + 1 < d->n ? (pos_t){w->cur.line + 1, 0} : (pos_t){w->cur.line, d->l[w->cur.line].len};
                doc_break(d);
                doc_delete(d, a, b, false);
                w->sel = false;
                set_cur(w, a, false);
                return;
            }
            case KEY_INS: return command(C_COPY);
            default: break;
        }
    }
    if (shift && c == KEY_DEL) return command(C_CUT);
    if (shift && c == KEY_INS) return command(C_PASTE);
    if (alt && c == KEY_BS) return command(C_UNDO);

    /* movement (Shift selects) */
    doc_t *d = w->doc;
    pos_t p = w->cur;
    bool moved = true, keep_want = false;
    const int th = text_h(w);
    switch (c) {
        case KEY_LEFT: p = ctrl ? word_left(d, p) : doc_left(d, p); break;
        case KEY_RIGHT: p = ctrl ? word_right(d, p) : doc_right(d, p); break;
        case KEY_UP:
            if (p.line > 0) p.line--, p.col = doc_col_at(d, p.line, w->want, tabsize);
            keep_want = true;
            break;
        case KEY_DOWN:
            if (p.line + 1 < d->n) p.line++, p.col = doc_col_at(d, p.line, w->want, tabsize);
            keep_want = true;
            break;
        case KEY_PGUP:
            p.line -= th - 1;
            if (p.line < 0) p.line = 0;
            w->top -= th - 1;
            if (w->top < 0) w->top = 0;
            p.col = doc_col_at(d, p.line, w->want, tabsize);
            keep_want = true;
            break;
        case KEY_PGDN:
            p.line += th - 1;
            if (p.line >= d->n) p.line = d->n - 1;
            w->top += th - 1;
            if (w->top > d->n - 1) w->top = d->n - 1;
            p.col = doc_col_at(d, p.line, w->want, tabsize);
            keep_want = true;
            break;
        case KEY_HOME:
            if (ctrl) p = (pos_t){0, 0};
            else {                                            /* the first non-blank, then the margin */
                int f = 0;
                while (f < d->l[p.line].len && (d->l[p.line].s[f] == ' ' || d->l[p.line].s[f] == '\t')) f++;
                p.col = p.col == f ? 0 : f;
            }
            break;
        case KEY_END:
            if (ctrl) p = (pos_t){d->n - 1, d->l[d->n - 1].len};
            else p.col = d->l[p.line].len;
            break;
        default: moved = false;
    }
    if (moved) {
        if (shift && !w->sel) w->anchor = w->cur, w->sel = true;
        if (!shift) w->sel = false;
        doc_break(d);
        set_cur(w, p, keep_want);
        return;
    }

    /* editing */
    switch (c) {
        case KEY_INS: overwrite = !overwrite; return;
        case KEY_ENTER: {
            char buf[130] = "\n";
            int n = 1;
            if (autoindent) {
                const char *s = d->l[w->cur.line].s;
                for (int i = 0; i < w->cur.col && (s[i] == ' ' || s[i] == '\t') && n < 128; i++) buf[n++] = s[i];
            }
            doc_break(d);
            insert_text(w, buf, n, false);
            return;
        }
        case KEY_BS:
            if (has_sel(w)) return delete_sel(w);
            if (pos_cmp(w->cur, (pos_t){0, 0})) {
                const pos_t a = doc_left(d, w->cur);
                doc_delete(d, a, w->cur, true);
                set_cur(w, a, false);
            }
            w->sel = false;
            return;
        case KEY_DEL:
            if (has_sel(w)) return delete_sel(w);
            doc_delete(d, w->cur, doc_right(d, w->cur), true);
            set_cur(w, w->cur, false);
            return;
        case KEY_TAB:
            if (shift || (has_sel(w) && w->anchor.line != w->cur.line)) return indent_lines(w, shift);
            if (use_tabs) insert_text(w, "\t", 1, true);
            else {
                const int v = doc_vcol(d, w->cur.line, w->cur.col, tabsize);
                const int n = tabsize - v % tabsize;
                insert_text(w, "                ", n, true);
            }
            return;
        default:
            if (KEY_IS_CHAR(c) && !ctrl && !alt) {
                char u[4];
                const int n = utf8_put(c, u);
                if (overwrite && !has_sel(w) && w->cur.col < d->l[w->cur.line].len)
                    doc_delete(d, w->cur, doc_right(d, w->cur), true);
                insert_text(w, u, n, true);
            }
    }
}

/* ---- the loop ---- */
void ide_edit(const char *path, const char *dir) {
    if (dir) strncpy(start_dir, dir, sizeof start_dir - 1);
    W = vid_cols(), H = vid_rows();
    /* the windows kept from last time: a file deleted since goes, one changed since is read again */
    for (int i = nwin - 1; i >= 0; i--) {
        doc_t *d = wins[i]->doc;
        if (!d->path[0] || d->modified) continue;
        if (!fsx_exists(d->path)) drop_win(i);
        else if (doc_changed_on_disk(d)) {
            char p[sizeof d->path];
            strcpy(p, d->path);
            doc_load(d, p);
            wins[i]->cur = doc_clamp(d, wins[i]->cur);
            wins[i]->sel = false;
            if (wins[i]->top >= d->n) wins[i]->top = 0;
        }
    }
    if (path) open_win(path);
    quit = false;
    void (*idle)(void) = sys_get_idle();
    sys_set_idle(ide_idle);
    while (!quit) {
        W = vid_cols(), H = vid_rows();
        for (int i = 0; i < nwin; i++) fit(wins[i]);
        draw();
        kbd_key_t k;
        sys_key(&k, -1);
        key(&k);
        if (quit) {
            /* every changed document saved, or its window closed without it, or the exit
             * cancelled; the rest stay open for the next time */
            for (int i = nwin - 1; i >= 0 && quit; i--) {
                if (!wins[i]->doc->modified) continue;
                act = i;
                draw();
                char t[80], m[160];
                win_title(wins[i], t, sizeof t);
                snprintf(m, sizeof m, "%s has changed.\nSave it?", t);
                const int a = ui_msg(&UI_DIALOG, "Information", m, "Yes|No|Cancel");
                if (a == 0) {
                    if (!save(wins[i])) quit = false;
                } else if (a == 1) {
                    drop_win(i);
                } else {
                    quit = false;
                }
            }
        }
    }
    sys_set_idle(idle);
    vid_cursor(0, 0, false);
}
