/*
 * frank-dev — a sheet of text cells drawn where the user can see it: on the
 * text screen, or, when a program has the screen in a graphics mode, into
 * the buffer being shown, with the font. For what must work from anywhere
 * (Setup). One sheet at a time; it puts back what it covered.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* the most rows and columns a sheet can have now (the screen, or the program's buffer) */
int cv_max_cols(void);
int cv_max_rows(void);
/* true while a program's graphics buffer is the screen: no dialogs on top of a sheet then */
bool cv_in_gfx(void);

/* Open a sheet of w x h cells, centred, filled with attr. false: it does not fit. */
bool cv_open(int w, int h, uint8_t attr);
/* x, y are the sheet's own (0, 0 its top left) */
void cv_put(int x, int y, uint32_t cp, uint8_t attr);
int cv_puts(int x, int y, const char *s, uint8_t attr);     /* UTF-8; cells used */
void cv_fill(int x, int y, int w, int h, uint32_t cp, uint8_t attr);
/* a double or single frame around the sheet's edge, a title centred in its top line */
void cv_frame(uint8_t attr, bool dbl, const char *title);
/* what was drawn so far, shown (the text screen is presented at the next poll anyway) */
void cv_present(void);
void cv_close(void);
