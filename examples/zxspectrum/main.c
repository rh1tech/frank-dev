/*
 * ZX Spectrum 48K for frank-dev: FRANK OS's emulator (rhea apps/source/zxspectrum)
 * on frank-dev's API: z80-core for the processor (z80_run_m33.S, in Thumb-2; C in
 * zx.c), the chips ZX Spectrum machine (zx.h, kbd.h, clk.h); this file is the
 * host: the Z80's bus, the screen (320x240,
 * the Spectrum's 256x192 and its border), the keys, the beeper, the tape.
 *
 * Build it on a PC (examples/zxspectrum/build.sh does this):
 *   tools/fkcc -O2 -I examples/zxspectrum -o zx.elf main.c z80_zx.c z80_zx.S
 * Or on the board, with TinyCC: run zx.c [game.tap], or Ctrl+F9 on zx.c in the IDE.
 * Run it:            run zx.elf [game.tap]
 *
 * Keys: the PC keyboard is the Spectrum's (Shift is CAPS SHIFT, Ctrl is
 * SYMBOL SHIFT, Backspace is DELETE, the arrows are CAPS SHIFT 5-8); F12
 * resets; Esc leaves. A TAP file given on the command line loads with LOAD "".
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <fk.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHIPS_ASSERT(c) ((void)(c))

#ifndef Z80_CONFIG_H
#define Z80_CONFIG_H "z80_config.h"
#endif
#include "z80_core.h"

/* The Z80 and its memory map: 1 KB pages, 0 where an access takes a call */
static z80_t zx_cpu;
uint8_t *zx_rpage[64], *zx_wpage[64];
static const uint8_t *zx_rom;
static FILE *tap;

#define CHIPS_IMPL
#include "chips_common.h"
#include "kbd.h"
#include "clk.h"
#include "zx.h"
#include "zx-roms.h"

static zx_t *ZX;

/* ---- the Z80's bus ---- */

#define ZX_TAPE_TRAP_ADDR 0x0556   /* LD-BYTES in the ROM */

static void zx_map(zx_t *sys, const uint8_t *rom) {
    zx_rom = rom;
    for (int i = 0; i < 16; i++) {
        zx_rpage[i] = (uint8_t *)rom + i * 0x400;
        zx_wpage[i] = 0;
        for (int bank = 0; bank < 3; bank++)
            zx_rpage[16 + bank * 16 + i] = zx_wpage[16 + bank * 16 + i] = sys->ram[bank] + i * 0x400;
    }
    zx_rpage[ZX_TAPE_TRAP_ADDR >> 10] = 0;
}

/* The ROM's page with the tape trap */
uint8_t zx_read(uint16_t addr) {
    if (addr == ZX_TAPE_TRAP_ADDR) return 0x76;     /* HALT */
    return zx_rom[addr & 0x3FFF];
}

void zx_write(uint16_t addr, uint8_t value) {       /* to the ROM */
    (void)addr;
    (void)value;
}

uint8_t zx_in(uint16_t port) {
    zx_t *sys = ZX;
    if ((port & 1) == 0) {                          /* the ULA */
        uint8_t data = (1 << 7) | (1 << 5);
        if (sys->last_fe_out & (1 << 3 | 1 << 4)) data |= 1 << 6;
        const uint16_t column_mask = (~(port >> 8)) & 0x00FF;
        data |= (~kbd_test_lines(&sys->kbd, column_mask)) & 0x1F;
        return data;
    }
    if ((port & 0xE0) == 0) return sys->kbd_joymask | sys->joy_joymask;   /* Kempston */
    return 0xFF;
}

void zx_out(uint16_t port, uint8_t value) {
    zx_t *sys = ZX;
    if ((port & 1) == 0) {
        sys->border_color = value & 7;
        sys->last_fe_out = value;
        sys->beeper_state = 0 != (value & (1 << 4));
    }
}

/* ---- the tape: a TAP file, read when the ROM's LD-BYTES runs ---- */

static void tape_trap(void *ud) {
    (void)ud;
    const uint8_t expected_flag = zx_cpu.af.hi;
    uint16_t dest = zx_cpu.ix.w;
    const uint16_t expected_len = zx_cpu.de.w;
    const bool is_load = (zx_cpu.af.lo & Z80_CF) != 0;
    FILE *f = tap;
    if (!is_load) {                                 /* VERIFY: pretend it matched */
        zx_cpu.af.lo |= Z80_CF;
        zx_cpu.pc.w = 0x05E2;
        return;
    }
    uint8_t hdr[3];
    if (fread(hdr, 1, 2, f) < 2) {                  /* the end: back to the start for the next LOAD */
        fseek(f, 0, SEEK_SET);
        zx_cpu.af.lo &= ~Z80_CF;
        zx_cpu.pc.w = 0x05E2;
        return;
    }
    const uint16_t block_len = hdr[0] | ((uint16_t)hdr[1] << 8);
    if (block_len < 2 || fread(&hdr[2], 1, 1, f) < 1) {
        zx_cpu.af.lo &= ~Z80_CF;
        zx_cpu.pc.w = 0x05E2;
        return;
    }
    const uint8_t flag = hdr[2];
    if (flag != expected_flag) {                    /* not the block asked for: skip it */
        fseek(f, block_len - 1, SEEK_CUR);
        zx_cpu.af.lo &= ~Z80_CF;
        zx_cpu.pc.w = 0x05E2;
        return;
    }
    const uint16_t data_len = block_len - 2;
    const uint16_t to_load = expected_len < data_len ? expected_len : data_len;
    uint8_t xor_check = flag, buf[128];
    uint16_t loaded = 0;
    while (loaded < to_load) {
        uint16_t chunk = to_load - loaded;
        if (chunk > sizeof buf) chunk = sizeof buf;
        const size_t br = fread(buf, 1, chunk, f);
        if (!br) break;
        for (size_t i = 0; i < br; i++) {
            if (dest >= 0x4000) zx_wpage[dest >> 10][dest & 0x3FF] = buf[i];
            dest++;
            xor_check ^= buf[i];
            loaded++;
        }
    }
    if (data_len > expected_len) {                  /* the rest, for the checksum */
        uint16_t skip = data_len - expected_len;
        while (skip) {
            const uint16_t chunk = skip > sizeof buf ? sizeof buf : skip;
            const size_t br = fread(buf, 1, chunk, f);
            if (!br) break;
            for (size_t i = 0; i < br; i++) xor_check ^= buf[i];
            skip -= (uint16_t)br;
        }
    }
    uint8_t sum;
    if (fread(&sum, 1, 1, f) == 1) xor_check ^= sum;
    zx_cpu.ix.w += to_load;
    zx_cpu.de.w -= to_load;
    if (xor_check == 0) {
        zx_cpu.af.lo |= Z80_CF;
        zx_cpu.af_alt.w |= 0x40;
    } else {
        zx_cpu.af.lo &= ~Z80_CF;
    }
    zx_cpu.pc.w = 0x05E2;
    if (feof(f)) fseek(f, 0, SEEK_SET);              /* multi-load games start over */
}

/* ---- the screen: 320x240, palette 0..15 the Spectrum's colours ---- */

#define BORDER_H 32
#define BORDER_V 24

static const unsigned zx_rgb[16] = {
    0x000000, 0x0000D7, 0xD70000, 0xD700D7, 0x00D700, 0x00D7D7, 0xD7D700, 0xD7D7D7,
    0x000000, 0x0000FF, 0xFF0000, 0xFF00FF, 0x00FF00, 0x00FFFF, 0xFFFF00, 0xFFFFFF,
};

static void draw(uint8_t *fb) {
    zx_t *sys = ZX;
    const uint8_t border = sys->border_color & 7;
    memset(fb, border, 320 * BORDER_V);
    memset(fb + 320 * (BORDER_V + 192), border, 320 * BORDER_V);
    const uint8_t *vmem = sys->ram[0];
    const bool flash = (sys->blink_counter & 0x10) != 0;
    for (int y = 0; y < 192; y++) {
        uint8_t *row = fb + (BORDER_V + y) * 320;
        memset(row, border, BORDER_H);
        memset(row + BORDER_H + 256, border, BORDER_H);
        uint8_t *d = row + BORDER_H;
        const int addr = ((y & 0xC0) << 5) | ((y & 0x07) << 8) | ((y & 0x38) << 2);
        const int attr_row = 0x1800 + ((y >> 3) << 5);
        for (int col = 0; col < 32; col++) {
            const uint8_t bits = vmem[addr + col], attr = vmem[attr_row + col];
            uint8_t ink = attr & 7, paper = (attr >> 3) & 7;
            const uint8_t bright = (attr & 0x40) ? 8 : 0;
            if ((attr & 0x80) && flash) {
                const uint8_t t = ink;
                ink = paper, paper = t;
            }
            ink += bright, paper += bright;
            for (int b = 7; b >= 0; b--) *d++ = (bits >> b) & 1 ? ink : paper;
        }
    }
}

/* ---- the keys: HID usages to the Spectrum's ---- */

static bool caps_held, sym_held;     /* CAPS SHIFT, SYMBOL SHIFT: from the modifier state */

static int hid_to_zx(uint8_t h) {
    if (h >= 0x04 && h <= 0x1D) return 'a' + (h - 0x04);
    if (h >= 0x1E && h <= 0x26) return '1' + (h - 0x1E);
    switch (h) {
        case 0x27: return '0';
        case 0x28: return 0x0D;     /* Enter */
        case 0x2C: return ' ';
        case 0x2A: return 0x0C;     /* Backspace: DELETE */
        case 0x50: return 0x08;     /* left */
        case 0x4F: return 0x09;     /* right */
        case 0x51: return 0x0A;     /* down */
        case 0x52: return 0x0B;     /* up */
        case 0xE1: case 0xE5: return 0x0E;   /* Shift: CAPS SHIFT */
        case 0xE0: case 0xE4: return 0x0F;   /* Ctrl: SYMBOL SHIFT */
        default: return -1;
    }
}

static void machine_init(zx_t *zx) {
    zx_desc_t desc;
    memset(&desc, 0, sizeof desc);
    desc.type = ZX_TYPE_48K;
    desc.joystick_type = ZX_JOYSTICKTYPE_NONE;
    desc.roms.zx48k.ptr = dump_amstrad_zx48k_bin;
    desc.roms.zx48k.size = sizeof(dump_amstrad_zx48k_bin);
    zx_map(zx, dump_amstrad_zx48k_bin);
    zx_init(zx, &desc);
    if (tap) {
        zx->tape_trap = tape_trap;
        zx->tape_trap_ud = zx;
        fseek(tap, 0, SEEK_SET);
    }
}

int main(int argc, char **argv) {
    zx_t *zx = calloc(1, sizeof *zx);
    uint8_t *ram = malloc(0x4000 * 3);
    int16_t *beeper = calloc(1152 * 2, sizeof(int16_t));
    if (!zx || !ram || !beeper) {
        printf("zx: not enough memory\n");
        return 1;
    }
    ZX = zx;
    zx->ram[0] = ram, zx->ram[1] = ram + 0x4000, zx->ram[2] = ram + 0x8000;
    zx->beeper_buf = beeper;
    zx->beeper_audio = fk_audio_open(15625) == 0;     /* one sample a scanline */
    if (argc > 1 && !(tap = fopen(argv[1], "rb"))) {
        printf("zx: cannot open %s\n", argv[1]);
        return 1;
    }
    uint8_t *fb = fk_gfx_mode(320, 240);
    if (!fb) {
        printf("zx: no memory for the screen\n");
        return 1;
    }
    for (int i = 0; i < 16; i++) fk_gfx_palette(i, zx_rgb[i]);
    machine_init(zx);

    /* with a tape: LOAD "" typed by itself once BASIC is up (J, SYMBOL+P twice, Enter) */
    static const struct { int key, sym; } autoload[] = {{'j', 0}, {'p', 1}, {'p', 1}, {0x0D, 0}};
    int auto_step = tap ? 0 : -1;
    unsigned frames = 0;
    unsigned long long t0 = fk_time_us();
    bool quit = false;
    while (!quit) {
        if (auto_step >= 0 && frames >= 150 && (frames - 150) % 6 == 0) {
            /* each key: down for three frames, up for three */
            const int i = (int)(frames - 150) / 6 / 2, down = ((frames - 150) / 6) % 2 == 0;
            if (i >= (int)(sizeof autoload / sizeof autoload[0])) auto_step = -1;
            else if (down) {
                if (autoload[i].sym) zx_key_down(zx, 0x0F);
                zx_key_down(zx, autoload[i].key);
            } else {
                zx_key_up(zx, autoload[i].key);
                if (autoload[i].sym) zx_key_up(zx, 0x0F);
            }
        }
        fk_keyev_t e;
        while (fk_key_event(&e)) {
            if (e.down && e.hid == 0x29) quit = true;                  /* Esc */
            else if (e.down && e.hid == 0x45) machine_init(zx);        /* F12 */
            else if (e.hid < 0xE0) {
                const int k = hid_to_zx(e.hid);
                if (k >= 0) {
                    if (e.down) zx_key_down(zx, k);
                    else zx_key_up(zx, k);
                }
            }
            /* CAPS SHIFT and SYMBOL SHIFT follow the modifiers every event
             * carries, not the Shift and Ctrl keys' own events: one of those
             * missed (a keyboard, a hub) left SYMBOL SHIFT up and Ctrl+P typed P */
            const bool cs = (e.mods & FK_MOD_SHIFT) != 0, ss = (e.mods & FK_MOD_CTRL) != 0;
            if (cs != caps_held) {
                caps_held = cs;
                if (cs) zx_key_down(zx, 0x0E);
                else zx_key_up(zx, 0x0E);
            }
            if (ss != sym_held) {
                sym_held = ss;
                if (ss) zx_key_down(zx, 0x0F);
                else zx_key_up(zx, 0x0F);
            }
        }
        /* one Spectrum frame (20 ms) in eight bursts; the beeper paces it. Every burst's
         * samples (one a scanline, 39 of them) go out at once: the machine keeps at most
         * 1152 and drops the rest, so waiting for a full block lost time (1.6% fast). */
        for (int burst = 0; burst < 8; burst++) {
            zx_exec(zx, 2500);
            if (zx->beeper_audio && zx->beeper_buf_pos) fk_audio_write(beeper, (unsigned)zx->beeper_buf_pos);
            zx->beeper_buf_pos = 0;
        }
        if (!zx->beeper_audio) {                    /* no sound: keep time by the clock */
            const unsigned long long due = t0 + (unsigned long long)(frames + 1) * 20000;
            while (fk_time_us() < due) fk_yield();
        }
        draw(fb);
        frames++;
    }
    const unsigned long long t = fk_time_us() - t0;
    fk_gfx_mode(0, 0);
    /* 32-bit values only: gcc 2.95 on the board passes a long long to a
     * variadic function where the firmware's printf does not look for it */
    const unsigned ms = (unsigned)(t / 1000), tenths = (unsigned)(frames * 10000000ull / (t ? t : 1));
    printf("zx: %u frames in %u ms (%u.%u frames a second, 50 is real time)\n", frames, ms, tenths / 10, tenths % 10);
    if (tap) fclose(tap);
    return 0;
}
