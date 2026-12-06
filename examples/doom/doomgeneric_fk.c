/*
 * DOOM for frank-dev: doomgeneric (ozkl's Chocolate Doom made easy to port)
 * on <fk.h>. The game draws 320x200 in 256 colours (CMAP256); this shows it
 * in frank-dev's 320x240 mode, takes the keys as HID usages and keeps time.
 *
 *   run /frankdev/games/doom.elf [-iwad /idtech1/DOOM2.WAD]
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later (as doomgeneric)
 */
#include <fk.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "doomgeneric.h"
#include "doomkeys.h"
#include "i_video.h"

void I_FK_SoundPump(void);
extern boolean palette_changed;
extern struct color colors[256];

static unsigned char *fb;
static unsigned long long t0;

void DG_Init(void) {
    fb = fk_gfx_open(320, 240, 8);
    if (!fb) {
        printf("doom: no 320x240 screen\n");
        fk_sleep_ms(2000);
    }
    fk_gfx_clear(0);
    t0 = fk_time_us();
}

void DG_DrawFrame(void) {
    int i;
    if (!fb) return;
    if (palette_changed) {
        for (i = 0; i < 256; i++) fk_gfx_palette(i, (unsigned)colors[i].r << 16 | (unsigned)colors[i].g << 8 | colors[i].b);
        palette_changed = false;
    }
    memcpy(fb + 20 * 320, DG_ScreenBuffer, 320 * 200);    /* the 200 rows in the middle of 240 */
    I_FK_SoundPump();   /* also while the screen melts: the game sends no updates then */
}

void DG_SleepMs(uint32_t ms) { fk_sleep_ms(ms); }
uint32_t DG_GetTicksMs(void) { return (uint32_t)((fk_time_us() - t0) / 1000); }
void DG_SetWindowTitle(const char *title) { (void)title; }

/* a HID usage as Doom's key; 0: none it wants */
static unsigned char doom_key(unsigned char hid) {
    if (hid >= 0x04 && hid <= 0x1D) return (unsigned char)('a' + hid - 0x04);
    if (hid >= 0x1E && hid <= 0x26) return (unsigned char)('1' + hid - 0x1E);
    if (hid >= 0x3A && hid <= 0x43) return (unsigned char)(KEY_F1 + hid - 0x3A);
    switch (hid) {
        case 0x27: return '0';
        case 0x28: case 0x58: return KEY_ENTER;
        case 0x29: return KEY_ESCAPE;
        case 0x2A: return KEY_BACKSPACE;
        case 0x2B: return KEY_TAB;
        case 0x2C: return KEY_USE;
        case 0x2D: return KEY_MINUS;
        case 0x2E: return KEY_EQUALS;
        case 0x36: return KEY_STRAFE_L;          /* , */
        case 0x37: return KEY_STRAFE_R;          /* . */
        case 0x44: return KEY_F11;
        case 0x45: return KEY_F12;
        case 0x48: return KEY_PAUSE;
        case 0x4F: return KEY_RIGHTARROW;
        case 0x50: return KEY_LEFTARROW;
        case 0x51: return KEY_DOWNARROW;
        case 0x52: return KEY_UPARROW;
        case 0xE0: case 0xE4: return KEY_FIRE;   /* Ctrl */
        case 0xE1: case 0xE5: return KEY_RSHIFT; /* Shift: run */
        case 0xE2: case 0xE6: return KEY_RALT;   /* Alt: strafe */
        default: return 0;
    }
}

int DG_GetKey(int *pressed, unsigned char *key) {
    fk_keyev_t e;
    fk_key_t t;
    while (fk_key_event(&e)) {
        const unsigned char k = doom_key(e.hid);
        if (!k) continue;
        *pressed = e.down, *key = k;
        return 1;
    }
    while (fk_key_get(&t)) {}                    /* typed keys: not the game's */
    return 0;
}

int main(int argc, char **argv) {
    /* the default IWAD unless one is given: run doom.elf [-timedemo demo1 ...] */
    static char *args[64] = {"doom", "-iwad", "/idtech1/DOOM.WAD"};
    int n = 1, iwad = 0, i;
    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-iwad")) iwad = 1;
    if (!iwad) n = 3;
    for (i = 1; i < argc && n < 63; i++) args[n++] = argv[i];
    args[n] = NULL;
    mkdir("/tmp", 0755);   /* the music: each song goes through /tmp/doom.mid (M_TempFile) */
    doomgeneric_Create(n, args);
    for (;;) doomgeneric_Tick();
}
