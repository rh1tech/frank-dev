/*
 * frank-dev — sound for programs (see audio.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>

/* at boot: the board's analog output (frank_audio AUTO: I2S DAC or PWM) */
void audio_init(void);
/* the settings' output and volume (sys/settings.h), again after a change */
void audio_apply(void);
const char *audio_output_name(void);
/* the program ended: its stream is closed */
void audio_prog_end(void);
void audio_drain(void);   /* the guard's timer: the buffer into the outputs */
