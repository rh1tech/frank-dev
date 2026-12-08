/*
 * frank-dev — keys (see kbd.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "kbd.h"

#include <stdio.h>
#include <string.h>

#include "frank/input.h"
#include "pico/stdlib.h"
#include "util/text.h"

#define QLEN 64
static kbd_key_t q[QLEN];
static volatile unsigned qh, qt;
static volatile bool break_seen;
static bool russian;
static volatile unsigned layout_changes;
static int switch_keys = KBD_SWITCH_ALT_SHIFT;
static bool caps;

static void put(kbd_key_t k) {
    if (qh - qt >= QLEN) return;
    q[qh % QLEN] = k;
    qh++;
}

/* HID usages 0x04..0x38, US layout: unshifted, shifted */
static const char us_lo[] = "abcdefghijklmnopqrstuvwxyz1234567890\r\x1b\b\t -=[]\\#;'`,./";
static const char us_hi[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\r\x1b\b\t _+{}|~:\"~<>?";
/* the Russian (ЙЦУКЕН) layout on the same keys; 0 keeps the US character */
static const uint16_t ru_lo[53] = {
    0x0444, 0x0438, 0x0441, 0x0432, 0x0443, 0x0430, 0x043F, 0x0440, 0x0448, 0x043E, 0x043B, 0x0434, 0x044C,  /* a..m: ф и с в у а п р ш о л д ь */
    0x0442, 0x0449, 0x0437, 0x0439, 0x043A, 0x044B, 0x0435, 0x0433, 0x043C, 0x0446, 0x0447, 0x043D, 0x044F,  /* n..z: т щ з й к ы е г м ц ч н я */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,                            /* 1..0, Enter, Esc, BS, Tab, space, - = */
    0x0445, 0x044A, 0, 0, 0x0436, 0x044D, 0x0451, 0x0431, 0x044E, '.',            /* [ ] \ # ; ' ` , . / : х ъ ж э ё б ю . */
};
/* shifted digits differ in the Russian layout: " № ; : ? */
static const uint16_t ru_digits_hi[10] = {'!', '"', 0x2116, ';', '%', ':', '?', '*', '(', ')'};

static uint32_t ru_upper(uint32_t c) {
    if (c >= 0x0430 && c <= 0x044F) return c - 0x20;
    if (c == 0x0451) return 0x0401;
    return c;
}

static void (*hotkey_fn)(void);
static volatile bool hotkey_pending;
static bool hotkey_running;

void kbd_set_hotkey(void (*fn)(void)) { hotkey_fn = fn; }

static void on_hid(uint8_t hid, uint8_t hmods) {
    uint8_t mods = 0;
    if (hmods & 0x22) mods |= KMOD_SHIFT;
    if (hmods & 0x11) mods |= KMOD_CTRL;
    if (hmods & 0x44) mods |= KMOD_ALT;
    if (hmods & 0x88) mods |= KMOD_GUI;
    if (hid == 0x45 && (mods & KMOD_GUI)) {       /* Win+F12: Setup */
        hotkey_pending = true;
        return;
    }
    kbd_key_t k = {0, mods, hid};
    if (hid >= 0x04 && hid <= 0x38) {
        const int i = hid - 0x04;
        const bool letter = hid <= 0x1D;
        bool shift = (mods & KMOD_SHIFT) != 0;
        if (caps && (letter || (russian && ru_lo[i] >= 0x0400))) shift = !shift;
        if (mods & (KMOD_CTRL | KMOD_ALT)) {
            k.code = (uint8_t)us_lo[i];                       /* Ctrl+S is 's' with Ctrl */
        } else if (russian && ru_lo[i]) {
            const uint32_t c = ru_lo[i];
            k.code = shift ? (c == '.' ? ',' : ru_upper(c)) : c;
        } else if (russian && shift && hid >= 0x1E && hid <= 0x27) {
            k.code = ru_digits_hi[hid - 0x1E];
        } else {
            k.code = (uint8_t)(shift ? us_hi[i] : us_lo[i]);
        }
        if (k.code == 'c' && (mods & KMOD_CTRL) && !(mods & KMOD_ALT)) break_seen = true;
    } else if (hid >= 0x3A && hid <= 0x45) {
        k.code = (uint32_t)(KEY_F1 + hid - 0x3A);
    } else {
        switch (hid) {
            case 0x39: caps = !caps; return;
            case 0x46: k.code = KEY_PRTSC; break;
            case 0x48: k.code = KEY_BREAK; break_seen = break_seen || (mods & KMOD_CTRL); break;
            case 0x49: k.code = KEY_INS; break;
            case 0x4A: k.code = KEY_HOME; break;
            case 0x4B: k.code = KEY_PGUP; break;
            case 0x4C: k.code = KEY_DEL; break;
            case 0x4D: k.code = KEY_END; break;
            case 0x4E: k.code = KEY_PGDN; break;
            case 0x4F: k.code = KEY_RIGHT; break;
            case 0x50: k.code = KEY_LEFT; break;
            case 0x51: k.code = KEY_DOWN; break;
            case 0x52: k.code = KEY_UP; break;
            case 0x54: k.code = '/'; break;
            case 0x55: k.code = '*'; break;
            case 0x56: k.code = '-'; break;
            case 0x57: k.code = '+'; break;
            case 0x58: k.code = KEY_ENTER; break;
            case 0x63: k.code = '.'; break;
            default:
                if (hid >= 0x59 && hid <= 0x62) {             /* keypad digits: NumLock assumed on */
                    k.code = hid == 0x62 ? '0' : (uint32_t)('1' + hid - 0x59);
                    break;
                }
                return;
        }
    }
    put(k);
}

void kbd_init(void) { frank_input_init(); }

#define RAWLEN 64
static kbd_raw_t raw[RAWLEN];
static volatile unsigned rh, rt;

static uint8_t to_kmod(uint8_t hmods) {
    return (uint8_t)(((hmods & 0x22) ? KMOD_SHIFT : 0) | ((hmods & 0x11) ? KMOD_CTRL : 0) | ((hmods & 0x44) ? KMOD_ALT : 0) |
                     ((hmods & 0x88) ? KMOD_GUI : 0));
}

static void raw_put(uint8_t hid, bool down, uint8_t hmods) {
    if (rh - rt >= RAWLEN) rt++;            /* full: the oldest goes */
    raw[rh % RAWLEN] = (kbd_raw_t){hid, down, to_kmod(hmods)};
    rh++;
}

bool kbd_raw_get(kbd_raw_t *e) {
    kbd_hotkey_run();
    if (rh == rt) return false;
    *e = raw[rt % RAWLEN];
    rt++;
    return true;
}

static void inj_drop(void);
void kbd_flush(void) {
    inj_drop();
    qt = qh;
    rt = rh;
    break_seen = false;
}

static void release_injected(void);

/* Key repeat. A PS/2 keyboard repeats by itself (a key held comes down again
 * and again); a USB one only says down and up, so the repeat is made here:
 * after 500 ms, 30 a second, while the key is held and the last one has been
 * taken (no run of keys after it is let go). A key that comes down again
 * while held is the keyboard's own repeat: then this one stands aside. */
#define REPEAT_DELAY_US 500000u
#define REPEAT_EVERY_US 33333u
static uint8_t rep_hid, rep_mods;
static bool rep_hw;
static uint32_t rep_next;

static void repeat_poll(void) {
    if (!rep_hid || rep_hw) return;
    const uint32_t now = time_us_32();
    if ((int32_t)(now - rep_next) < 0) return;
    if (qh - qt == 0) on_hid(rep_hid, rep_mods);
    rep_next = now + REPEAT_EVERY_US;
}

void kbd_poll(void) {
    frank_input_poll();
    release_injected();
    frank_key_t ev;
    static uint8_t held_mods;
    while (frank_input_key(&ev)) {
        raw_put(ev.key, ev.down, ev.modifiers);
        if (rep_hid) rep_mods = ev.modifiers;           /* Shift taken or let go while held */
        if (!ev.down && ev.key == rep_hid) rep_hid = 0;
        if (ev.down && ev.key < 0xE0 && ev.key != 0x39) {
            if (ev.key == rep_hid) rep_hw = true;       /* the keyboard repeats it itself */
            else rep_hid = ev.key, rep_mods = ev.modifiers, rep_hw = false,
                 rep_next = time_us_32() + REPEAT_DELAY_US;
        }
        /* The layout, RU/EN: Alt+Shift or Ctrl+Shift pressed alone (it changes when
         * they are let go, so Alt+Shift+letter stays a shortcut), or Alt+Space */
        const bool modkey = ev.key >= 0xE0 && ev.key <= 0xE7;
        if (modkey) {
            if (ev.down) held_mods |= ev.modifiers;
            else if (held_mods) {
                const bool sh = held_mods & 0x22, ctrl = held_mods & 0x11, alt = held_mods & 0x44;
                if ((switch_keys == KBD_SWITCH_ALT_SHIFT && sh && alt && !ctrl) ||
                    (switch_keys == KBD_SWITCH_CTRL_SHIFT && sh && ctrl && !alt))
                    russian = !russian, layout_changes++;
                held_mods = 0;
            }
            continue;
        }
        held_mods = 0;
        if (switch_keys == KBD_SWITCH_ALT_SPACE && ev.key == 0x2C && (ev.modifiers & 0x44) && !(ev.modifiers & 0x11)) {
            if (ev.down) russian = !russian, layout_changes++;
            if (rep_hid == 0x2C) rep_hid = 0;
            continue;                                   /* not a space, not Alt+Space */
        }
        if (ev.down) on_hid(ev.key, ev.modifiers);
    }
    repeat_poll();
}

bool kbd_hotkey_run(void) {
    if (!hotkey_pending || hotkey_running) return false;
    hotkey_pending = false;
    if (!hotkey_fn) return false;
    hotkey_running = true;
    hotkey_fn();
    hotkey_running = false;
    hotkey_pending = false;         /* the Win+F12 that closed it */
    kbd_flush();                    /* what was typed in it is not for the screen behind */
    return true;
}

bool kbd_hotkey_take(void) {
    const bool p = hotkey_pending;
    hotkey_pending = false;
    return p;
}

bool kbd_get(kbd_key_t *k) {
    kbd_hotkey_run();
    if (qh == qt) return false;
    *k = q[qt % QLEN];
    qt++;
    return true;
}

bool kbd_peek(kbd_key_t *k) {
    if (qh == qt) return false;
    *k = q[qt % QLEN];
    return true;
}

bool kbd_break(void) {
    const bool b = break_seen;
    break_seen = false;
    return b;
}

bool kbd_russian(void) { return russian; }
void kbd_set_russian(bool on) {
    if (on != russian) russian = on, layout_changes++;
}
unsigned kbd_layout_changes(void) { return layout_changes; }
void kbd_set_switch(int keys) { switch_keys = keys; }

/* a key typed from the console also goes down and, 150 ms later, up in the raw
 * queue, so programs that read held keys can be driven from the bench */
/* The keys typed from the console, played to the held-key queue one after
 * another as fingers would: the modifiers and the key down, up 60 ms later,
 * the next 40 ms after that (a program that scans held keys, an emulator's
 * keyboard matrix, sees each one alone) */
static struct {
    uint8_t hid, want, hmods;
} inj[64];
static unsigned inj_head, inj_tail;
static int inj_phase;               /* 0 idle, 1 down (until inj_at), 2 the gap */
static uint32_t inj_at;
static const uint8_t mod_hid[4] = {0xE1, 0xE0, 0xE2, 0xE3};   /* Shift, Ctrl, Alt, GUI */

static uint8_t hid_of(uint32_t code, bool *shift) {
    static const char plain[] = "-=[]\\#;'`,./", shifted[] = "_+{}|~:\"~<>?";
    static const uint8_t usage[] = {0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38};
    static const char num_shift[] = ")!@#$%^&*(";
    *shift = false;
    if (code >= 'a' && code <= 'z') return (uint8_t)(0x04 + code - 'a');
    if (code >= 'A' && code <= 'Z') return *shift = true, (uint8_t)(0x04 + code - 'A');
    if (code >= '1' && code <= '9') return (uint8_t)(0x1E + code - '1');
    if (code < 0x80 && code > ' ') {
        const char *p = strchr(num_shift, (int)code);
        if (p) return *shift = true, p == num_shift ? 0x27 : (uint8_t)(0x1E + (p - num_shift) - 1);
        if ((p = strchr(plain, (int)code)) != NULL && code != '#') return usage[p - plain];
        if ((p = strchr(shifted, (int)code)) != NULL && code != '~') return *shift = true, usage[p - shifted];
        if (code == '~') return *shift = true, 0x35;
    }
    switch (code) {
        case '0': return 0x27;
        case KEY_ENTER: return 0x28;
        case KEY_ESC: return 0x29;
        case KEY_BS: return 0x2A;
        case KEY_TAB: return 0x2B;
        case ' ': return 0x2C;
        case KEY_INS: return 0x49;
        case KEY_HOME: return 0x4A;
        case KEY_PGUP: return 0x4B;
        case KEY_DEL: return 0x4C;
        case KEY_END: return 0x4D;
        case KEY_PGDN: return 0x4E;
        case KEY_RIGHT: return 0x4F;
        case KEY_LEFT: return 0x50;
        case KEY_DOWN: return 0x51;
        case KEY_UP: return 0x52;
        default: return code >= KEY_F1 && code <= KEY_F12 ? (uint8_t)(0x3A + code - KEY_F1) : 0;
    }
}

void kbd_push(uint32_t code, uint8_t mods) {
    if (code == KEY_F12 && (mods & KMOD_GUI)) {       /* "key w-f12": Setup */
        hotkey_pending = true;
        return;
    }
    if (code == 'c' && (mods & KMOD_CTRL)) break_seen = true;
    put((kbd_key_t){code, mods, 0});
    bool shift;
    const uint8_t hid = hid_of(code, &shift);
    if (!hid || inj_head - inj_tail >= 64) return;
    const uint8_t want = (uint8_t)(mods | (shift ? KMOD_SHIFT : 0));
    const uint8_t hmods = (uint8_t)((want & KMOD_SHIFT ? 0x02 : 0) | (want & KMOD_CTRL ? 0x01 : 0) |
                                    (want & KMOD_ALT ? 0x04 : 0) | (want & KMOD_GUI ? 0x08 : 0));
    inj[inj_head++ & 63] = (typeof(inj[0])){hid, want, hmods};
}

/* the keys typed from the console and not yet played: gone (a key down is let up) */
static void inj_drop(void) {
    if (inj_phase == 1) {
        const typeof(inj[0]) *k = &inj[inj_tail & 63];
        raw_put(k->hid, false, 0);
        for (int m = 0; m < 4; m++)
            if (k->want & (1 << m)) raw_put(mod_hid[m], false, 0);
    }
    inj_tail = inj_head, inj_phase = 0;
}

static void release_injected(void) {
    const uint32_t now = time_us_32();
    if (inj_phase && (int32_t)(now - inj_at) < 0) return;
    if (inj_phase == 1) {                            /* the key up, then its modifiers */
        const typeof(inj[0]) *k = &inj[inj_tail & 63];
        raw_put(k->hid, false, 0);
        for (int m = 0; m < 4; m++)
            if (k->want & (1 << m)) raw_put(mod_hid[m], false, 0);
        inj_tail++;
        inj_phase = 2, inj_at = now + 40000u;
        return;
    }
    inj_phase = 0;
    if (inj_tail == inj_head) return;
    const typeof(inj[0]) *k = &inj[inj_tail & 63];  /* the modifiers down, then the key */
    for (int m = 0; m < 4; m++)
        if (k->want & (1 << m)) raw_put(mod_hid[m], true, k->hmods);
    raw_put(k->hid, true, k->hmods);
    inj_phase = 1, inj_at = now + 60000u;
}

static const struct { const char *n; uint32_t c; } names[] = {
    {"enter", KEY_ENTER}, {"ret", KEY_ENTER}, {"esc", KEY_ESC}, {"tab", KEY_TAB}, {"bs", KEY_BS},
    {"space", ' '}, {"up", KEY_UP}, {"down", KEY_DOWN}, {"left", KEY_LEFT}, {"right", KEY_RIGHT},
    {"home", KEY_HOME}, {"end", KEY_END}, {"pgup", KEY_PGUP}, {"pgdn", KEY_PGDN}, {"ins", KEY_INS},
    {"del", KEY_DEL}, {"break", KEY_BREAK}, {"prtsc", KEY_PRTSC},
    {"f1", KEY_F1}, {"f2", KEY_F2}, {"f3", KEY_F3}, {"f4", KEY_F4}, {"f5", KEY_F5}, {"f6", KEY_F6},
    {"f7", KEY_F7}, {"f8", KEY_F8}, {"f9", KEY_F9}, {"f10", KEY_F10}, {"f11", KEY_F11}, {"f12", KEY_F12},
};

bool kbd_push_name(const char *s) {
    uint8_t mods = 0;
    for (;;) {
        if (!strncmp(s, "c-", 2)) mods |= KMOD_CTRL;
        else if (!strncmp(s, "a-", 2)) mods |= KMOD_ALT;
        else if (!strncmp(s, "s-", 2)) mods |= KMOD_SHIFT;
        else if (!strncmp(s, "w-", 2)) mods |= KMOD_GUI;
        else break;
        s += 2;
    }
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++)
        if (!strcmp(s, names[i].n)) {
            kbd_push(names[i].c, mods);
            return true;
        }
    const char *p = s;
    const uint32_t cp = utf8_next(&p);
    if (cp && !*p) {          /* one character */
        kbd_push(cp, mods);
        return true;
    }
    return false;
}

const char *kbd_name(const kbd_key_t *k, char *buf, int n) {
    const char *base = NULL;
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++)
        if (names[i].c == k->code) {
            base = names[i].n;
            break;
        }
    char one[8];
    if (!base) {
        if (KEY_IS_CHAR(k->code)) one[utf8_put(k->code, one)] = 0;
        else snprintf(one, sizeof one, "0x%lX", (unsigned long)k->code);
        base = one;
    }
    snprintf(buf, (size_t)n, "%s%s%s%s%s", k->mods & KMOD_CTRL ? "c-" : "", k->mods & KMOD_ALT ? "a-" : "",
             k->mods & KMOD_GUI ? "w-" : "", k->mods & KMOD_SHIFT && !KEY_IS_CHAR(k->code) ? "s-" : "", base);
    return buf;
}
