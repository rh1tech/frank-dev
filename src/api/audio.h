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

#include <stdint.h>
/* A PicoMite app's sound (app/app.c): 16-bit stereo at 44.1 kHz that fill
 * makes 1024 frames at a time, called from the guard's timer (twice before
 * this returns). The rate, or -2 when sound is playing already. */
int audio_fill_start(void (*fill)(int16_t *buf, uint32_t frames));
void audio_fill_stop(void);
void audio_fill_hold(bool on);   /* fill not called meanwhile (the app changes what it reads) */

/* The mixer (from the guard's timer, at 44.1 kHz, over the stream above):
 * music.c's music, which adds n frames (L, R pairs at 16-bit scale) to lr;
 * NULL: none */
void audio_set_music(void (*mix)(int32_t *lr, unsigned n));
/* A sound effect: frames of ch (1, 2) 16-bit channels at rate, played from
 * memory (it must stay there while it plays) at vol 0..100 and pan -100
 * (left) .. 100, again and again if loop. The voice (0..7), or -1: none free */
int audio_voice_start(const int16_t *data, uint32_t frames, int ch, uint32_t rate, int vol, int pan, bool loop);
void audio_voice_change(int voice, int vol, int pan, uint32_t rate);   /* vol -1, pan -1000, rate 0: kept */
void audio_voice_stop(int voice);         /* faded out over 5 ms; -1: all */
void audio_voice_drop_data(const void *data);   /* any voice playing data: stopped at once */
bool audio_voice_playing(int voice);
