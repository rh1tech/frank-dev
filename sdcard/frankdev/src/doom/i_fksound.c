/*
 * DOOM for frank-dev: the sound. The effects (DMX lumps: 8-bit unsigned
 * mono at 11 kHz, mostly) are mixed on 8 channels with the OPL music
 * (snd/opl_fk.c, emu8950) at the OPL's rate, and written to the board with
 * fk_audio_write(), which resamples to 44.1 kHz. I_FK_SoundPump() tops the
 * board's buffer up (93 ms); the game calls it every frame (I_UpdateSound,
 * DG_DrawFrame).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later (as doomgeneric)
 */
#include <fk.h>
#include <string.h>

#include "deh_str.h"
#include "doomtype.h"
#include "i_sound.h"
#include "m_misc.h"
#include "opl_fk.h"
#include "w_wad.h"
#include "z_zone.h"

#define CHANNELS 8
#define CHUNK 512

typedef struct {
    const uint8_t *data;     /* NULL: free */
    uint32_t len, pos, step; /* pos and step 16.16 in samples */
    int lvol, rvol;          /* 0..254 */
} channel_t;

typedef struct {
    const uint8_t *data;
    uint32_t len, rate;
} sound_t;

/* the config's sample-rate options (i_sound.c binds them; not used here) */
int use_libsamplerate = 0;
float libsamplerate_scale = 0.65f;

static channel_t ch[CHANNELS];
static boolean use_prefix, opened;

void I_FK_SoundPump(void);

static boolean snd_init(boolean use_sfx_prefix) {
    use_prefix = use_sfx_prefix;
    memset(ch, 0, sizeof ch);
    if (!opened && fk_audio_open(OPL_FK_RATE) == 0) opened = true;
    return opened;
}

static void snd_shutdown(void) {
    if (opened) fk_audio_close();
    opened = false;
}

static int snd_lump(sfxinfo_t *sfx) {
    char name[9];
    if (sfx->link) sfx = sfx->link;
    if (use_prefix) M_snprintf(name, sizeof name, "ds%s", DEH_String(sfx->name));
    else M_StringCopy(name, DEH_String(sfx->name), sizeof name);
    return W_GetNumForName(name);
}

/* the lump as samples: header (3, rate, length), 16 bytes of padding at each end */
static sound_t *snd_load(sfxinfo_t *sfx) {
    int lump;
    const uint8_t *d;
    unsigned size;
    uint32_t rate, len;
    sound_t *s;
    if (sfx->driver_data) return sfx->driver_data;
    lump = sfx->lumpnum >= 0 ? sfx->lumpnum : snd_lump(sfx);
    d = W_CacheLumpNum(lump, PU_STATIC);
    size = W_LumpLength(lump);
    if (size < 8 || d[0] != 3 || d[1] != 0) return NULL;
    rate = d[2] | d[3] << 8, len = d[4] | d[5] << 8 | (uint32_t)d[6] << 16 | (uint32_t)d[7] << 24;
    if (len > size - 8) len = size - 8;
    d += 8;
    if (len > 48) d += 16, len -= 32;
    s = Z_Malloc(sizeof *s, PU_STATIC, NULL);
    s->data = d, s->len = len, s->rate = rate ? rate : 11025;
    sfx->driver_data = s;
    return s;
}

static void snd_params(int c, int vol, int sep) {
    if (c < 0 || c >= CHANNELS) return;
    if (vol < 0) vol = 0;
    if (vol > 127) vol = 127;
    if (sep < 0) sep = 0;
    if (sep > 254) sep = 254;
    ch[c].lvol = (254 - sep) * vol / 127;
    ch[c].rvol = sep * vol / 127;
}

static int snd_start(sfxinfo_t *sfx, int c, int vol, int sep) {
    const sound_t *s;
    if (c < 0 || c >= CHANNELS) return -1;
    s = snd_load(sfx);
    if (!s) return -1;
    ch[c].data = NULL;
    ch[c].len = s->len, ch[c].pos = 0;
    ch[c].step = (uint32_t)(((uint64_t)s->rate << 16) / OPL_FK_RATE);
    snd_params(c, vol, sep);
    ch[c].data = s->data;
    return c;
}

static void snd_stop(int c) {
    if (c >= 0 && c < CHANNELS) ch[c].data = NULL;
}

static boolean snd_playing(int c) { return c >= 0 && c < CHANNELS && ch[c].data != NULL; }

static void snd_cache(sfxinfo_t *sounds, int n) {
    (void)sounds, (void)n;   /* loaded when first played */
}

static void snd_update(void) { I_FK_SoundPump(); }

/* the next n frames: the effects in stereo, the music (mono) in both sides */
static void mix(short *out, unsigned n) {
    static int32_t music[CHUNK];
    unsigned i;
    int c;
    memset(music, 0, n * sizeof music[0]);
    OPL_FK_Mix(music, n);
    for (i = 0; i < n; i++) {
        int32_t l = 2 * music[i], r = 2 * music[i];   /* the OPL is quiet next to the effects */
        for (c = 0; c < CHANNELS; c++) {
            channel_t *h = &ch[c];
            uint32_t at;
            int v;
            if (!h->data) continue;
            at = h->pos >> 16;
            if (at >= h->len) {
                h->data = NULL;
                continue;
            }
            v = (int)h->data[at] - 128;
            l += v * h->lvol, r += v * h->rvol;
            h->pos += h->step;
        }
        out[2 * i] = (short)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        out[2 * i + 1] = (short)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
}

void I_FK_SoundPump(void) {
    static short buf[2 * CHUNK];
    static boolean busy;
    if (busy) return;
    if (!opened && fk_audio_open(OPL_FK_RATE) == 0) opened = true;
    if (!opened) return;
    busy = true;   /* a music callback may end up here again */
    for (;;) {
        const unsigned room = fk_audio_free();
        unsigned n;
        if (room < 128) break;
        n = room > CHUNK ? CHUNK : room;
        mix(buf, n);
        fk_audio_write(buf, n);
    }
    busy = false;
}

static snddevice_t sound_devices[] = {SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_WAVEBLASTER,
                                      SNDDEVICE_SOUNDCANVAS, SNDDEVICE_AWE32};

sound_module_t DG_sound_module = {
    sound_devices, arrlen(sound_devices), snd_init, snd_shutdown, snd_lump, snd_update,
    snd_params, snd_start, snd_stop, snd_playing, snd_cache,
};
