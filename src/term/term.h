/*
 * frank-dev — the text terminal and the screen's text calls. Text is UTF-8;
 * one code point is one cell.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>

/* ---- the screen ---- */
void scr_put(int x, int y, uint32_t cp, uint8_t attr);
/* a UTF-8 string from (x, y), clipped to the screen; returns the cells used */
int scr_puts(int x, int y, const char *s, uint8_t attr);
/* at most w cells; the rest of the w cells filled with spaces when pad */
int scr_putsn(int x, int y, const char *s, int w, uint8_t attr, bool pad);
void scr_fill(int x, int y, int w, int h, uint32_t cp, uint8_t attr);
/* the attribute alone, characters kept */
void scr_attr(int x, int y, int w, uint8_t attr);
uint32_t scr_get_cp(int x, int y);

/* ---- the terminal: a cursor that writes, wraps and scrolls in a window ---- */
void term_window(int x, int y, int w, int h);   /* the whole screen by default */
void term_attr(uint8_t attr);
uint8_t term_get_attr(void);
void term_goto(int x, int y);                   /* inside the window */
void term_where(int *x, int *y);
void term_size(int *w, int *h);           /* the window's */
void term_erase_line(int how);            /* from the cursor: 0 to the end, 1 to the start, 2 all */
void term_clear(void);
void term_putc(uint32_t cp);                    /* \n \r \b \t handled */
void term_puts(const char *s);                  /* UTF-8 */
void term_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void term_vprintf(const char *fmt, va_list ap);
void term_show_cursor(bool on);
