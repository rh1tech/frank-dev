/*
 * frank-dev — Setup: the settings sheet on Win+F12, from anywhere (the
 * commander, the IDE, a program waiting for a key, even one in a graphics
 * mode), in the manner of frank-286's settings screen: rows of
 * "Setting:  < value >", Left and Right change one, Enter acts, Esc leaves.
 * Changes apply at once and are saved to the settings file when the sheet
 * closes.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>

/* the sheet, until Esc (kbd_set_hotkey(setup_open) at boot) */
void setup_open(void);
/* grows every time the sheet closed with something changed that a screen
 * behind it may want to redraw for (hidden files, the drives) */
unsigned setup_generation(void);
/* the network dialog (also F9, Network in the commander): the state, then
 * scan and join, or leave; text mode only */
void setup_network(void);
