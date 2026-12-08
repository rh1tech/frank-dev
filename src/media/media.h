/*
 * frank-dev — pictures and sound files: PicoMite V8's LOAD JPG/PNG/BMP and
 * PLAY MP3/FLAC/WAV/MODFILE, on the decoders of third_party/media.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* ---- pictures (image.c): PNG, JPEG (progressive too), BMP, GIF, TGA ---- */
typedef struct {
    int w, h;
    uint8_t *rgb;           /* w * h * 3 bytes, R G B, in PSRAM (image_free) */
} image_t;

bool image_is(const char *path);           /* by its extension */
/* The picture, made smaller to fit max_w x max_h (0: as it is) keeping its
 * shape. 0, or -1 with image_error() saying why. */
int image_load(const char *path, int max_w, int max_h, image_t *im);
void image_free(image_t *im);
const char *image_error(void);
/* the commander's viewer: the picture on the whole screen; Esc leaves,
 * PgUp/PgDn (or Space, Backspace) the folder's next and previous pictures */
void image_view(const char *path);

/* ---- sound files (music.c): MP3, FLAC, WAV, MOD ---- */
bool music_is(const char *path);
/* The commander's player: the file played with its time and a bar; Space
 * pauses, the arrows seek 10 s, + and - the volume, Esc stops. */
void music_view(const char *path);
/* in the background, without the player (the shell's play) */
int music_play(const char *path);          /* 0, or -1: not a sound file it plays */
void music_stop(void);
void music_pause(bool on);
void music_status(char *buf, int cap);     /* "playing x.mp3 1:02 / 3:40", "" for none */
