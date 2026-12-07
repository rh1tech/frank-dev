/*
 * frank-dev — keys: frank-sdk's input events (HID usages, PS/2 or USB) as key
 * records, and keys typed from the console for scripted tests.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A key's code is the Unicode character it types (by the layout in use:
 * US English or Russian, Ctrl+Shift switches) or one of KEY_* below, which
 * lie above Unicode. Enter, Esc, Tab and Backspace have their ASCII codes.
 * With Ctrl or Alt held a letter key keeps its US letter (lower case) and the
 * modifier says the rest: Ctrl+S is {'s', KMOD_CTRL} in either layout.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define KEY_BS     0x08
#define KEY_TAB    0x09
#define KEY_ENTER  0x0D
#define KEY_ESC    0x1B
enum {
    KEY_UP = 0x110000, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END, KEY_PGUP, KEY_PGDN,
    KEY_INS, KEY_DEL, KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8,
    KEY_F9, KEY_F10, KEY_F11, KEY_F12, KEY_BREAK, KEY_PRTSC,
};
/* a character key (not a function or cursor key, not a control code) */
#define KEY_IS_CHAR(c) ((c) >= 0x20 && (c) < 0x110000)

#define KMOD_SHIFT 0x01
#define KMOD_CTRL  0x02
#define KMOD_ALT   0x04
#define KMOD_GUI   0x08     /* the Windows / Command key */

typedef struct {
    uint32_t code;
    uint8_t mods;
    uint8_t hid;     /* the HID usage, 0 for a key typed from the console */
} kbd_key_t;

void kbd_init(void);
/* From the main loop: input devices polled, events turned into keys. */
void kbd_poll(void);
bool kbd_get(kbd_key_t *k);
bool kbd_peek(kbd_key_t *k);
/* Ctrl+Break or Ctrl+C seen since the last call */
bool kbd_break(void);
bool kbd_russian(void);
/* how often the layout changed (a screen that shows it redraws when this moves) */
unsigned kbd_layout_changes(void);
/* the keys that switch RU/EN */
enum { KBD_SWITCH_ALT_SHIFT, KBD_SWITCH_CTRL_SHIFT, KBD_SWITCH_ALT_SPACE };
void kbd_set_switch(int keys);
void kbd_set_russian(bool on);

/* Every key going down and up, modifier keys too, as HID usages: for programs
 * that need keys held (games, emulators). Filled alongside the keys above. */
typedef struct {
    uint8_t hid;
    uint8_t down;
    uint8_t mods;    /* KMOD_* after this event */
} kbd_raw_t;
bool kbd_raw_get(kbd_raw_t *e);
/* both queues emptied */
void kbd_flush(void);

/* A key in, as if typed (console injection) */
void kbd_push(uint32_t code, uint8_t mods);
/* "f5", "c-s", "a-x", "s-up", "w-f12", "enter", "esc", "x": false when unknown */
bool kbd_push_name(const char *name);

/* Win+F12, the Setup hotkey: never queued as a key; fn runs instead, from
 * the next kbd_get() or kbd_raw_get() of whoever reads keys, or from
 * kbd_hotkey_run() (a running program's every call into the firmware), so
 * always from the main loop between two operations, never from kbd_poll.
 * Not again while it runs; the keys typed in it are gone when it ends. */
void kbd_set_hotkey(void (*fn)(void));
/* run fn if Win+F12 was pressed; true if it ran */
bool kbd_hotkey_run(void);
/* Win+F12 pressed (while fn runs: it asks to be closed); clears it */
bool kbd_hotkey_take(void);
/* A key's name for logs and the console (UTF-8) */
const char *kbd_name(const kbd_key_t *k, char *buf, int n);
