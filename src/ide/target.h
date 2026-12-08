/*
 * frank-dev — Make firmware's choice of the board it is for (target.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>

#include "player/uf2.h"

/* The board (this one, or one whose players are on the card), its video
 * output, the CPU's, the PSRAM's and the flash's clocks; the last choice is
 * offered again (settings, [uf2]). The choice into t, the board into b.
 * false: Esc. */
bool target_dialog(uf2_target_t *t, uf2_board_t *b);
