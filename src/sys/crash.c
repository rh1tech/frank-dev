/*
 * frank-dev — the blue screen: what a crash looks like (frank-sdk calls
 * frank_crash_screen() from its HardFault handler and its panic), in the
 * manner of Windows 95's and of FRANK OS's (rhea, src/main.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Core 1 draws the screen from the cells and goes on while core 0 is dead,
 * so the screen is cells written here and presented. Nothing here allocates
 * or waits (the crash may be "out of memory", or inside the heap's lock): no
 * printf family, the numbers are put together by hand. The sound is stopped
 * first: the output DMA loops its ring and would buzz for the ten seconds.
 * A crash on core 1, or before the video started, shows nothing (the
 * console still says it, and bootinfo after the restart).
 */
#ifndef FRANK_HOST    /* the desktop build has no fault handler to call it */
#include <stdint.h>
#include <string.h>

#include "api/prog.h"
#include "frank/platform.h"
#include "hardware/structs/dma.h"
#include "term/term.h"
#include "video/vid.h"

#define A_BLUE  0x1F        /* white on blue */
#define A_TITLE 0x71        /* blue on grey, the title */
#define A_DIM   0x17

/* ---- text without printf ---- */

typedef struct {
    char s[112];
    int n;
} line_t;

static void add(line_t *l, const char *t) {
    while (*t && l->n < (int)sizeof l->s - 1) l->s[l->n++] = *t++;
    l->s[l->n] = 0;
}

static void hex(line_t *l, uint32_t v) {
    static const char digits[] = "0123456789ABCDEF";
    char t[9];
    for (int i = 7; i >= 0; i--, v >>= 4) t[i] = digits[v & 15];
    t[8] = 0;
    add(l, t);
}

static void num(line_t *l, unsigned v) {
    char t[12];
    int i = 11;
    t[i] = 0;
    do t[--i] = (char)('0' + v % 10), v /= 10;
    while (v);
    add(l, &t[i]);
}

static void reg(line_t *l, const char *name, uint32_t v) {
    add(l, name);
    add(l, " ");
    hex(l, v);
    add(l, "  ");
}

/* ---- what happened, in words ---- */

static const char *fault_words(const frank_crash_t *c, uint32_t *addr, bool *has_addr) {
    const uint32_t f = c->cfsr;
    *has_addr = false;
    if (f & (1u << 25)) return "Division by zero";
    if (f & (1u << 24)) return "Unaligned memory access";
    if (f & (1u << 20)) return "Stack overflow";
    if (f & (1u << 16)) return "Invalid instruction";
    if (f & (1u << 17)) return "Invalid state (a jump into ARM code, or to an even address)";
    if (f & (1u << 18)) return "Invalid return from an interrupt";
    if (f & (1u << 19)) return "Coprocessor instruction with the coprocessor off";
    if (f & (1u << 1)) {
        if (f & (1u << 7)) *addr = c->mmfar, *has_addr = true;
        return "Memory access violation";
    }
    if (f & (1u << 0)) return "Instruction fetch from a forbidden address";
    if (f & (1u << 9)) {
        if (f & (1u << 15)) *addr = c->bfar, *has_addr = true;
        return "Bus error";
    }
    if (f & (1u << 10)) return "Bus error (imprecise: the write before)";
    if (f & (1u << 8)) return "Bus error fetching an instruction";
    if (c->hfsr & (1u << 1)) return "Bad interrupt vector";
    return "Fault";
}

/* where the PC was: the firmware in flash, a program in PSRAM, code in RAM */
static void where(line_t *l, uint32_t pc) {
    const char *p = prog_current();
    if (pc >= 0x11000000u && pc < 0x12000000u) {
        add(l, " in ");
        if (p) {
            const char *n = strrchr(p, '/');
            add(l, n ? n + 1 : p);
        } else {
            add(l, "a program");
        }
    } else if (pc >= 0x10000000u && pc < 0x11000000u) {
        add(l, " in frank-dev");
    } else if (pc >= 0x20000000u && pc < 0x20090000u) {
        add(l, " in RAM");
    }
}

/* ---- the screen ---- */

static int X0, W;

static void put(int y, const char *s, uint8_t a) { scr_putsn(X0, y, s, W, a, true); }

static void silence(void) {
    /* every DMA channel that feeds a PIO (I2S) or the PWM (the analog output) */
    for (int ch = 0; ch < 16; ch++) {
        const uint32_t to = dma_hw->ch[ch].write_addr;
        const bool pio = to >= 0x50200000u && to < 0x50500000u;
        const bool pwm = to >= 0x400a8000u && to < 0x400b0000u;
        if ((pio || pwm) && (dma_hw->ch[ch].ctrl_trig & DMA_CH0_CTRL_TRIG_BUSY_BITS)) {
            dma_hw->abort = 1u << ch;
            for (int i = 0; i < 100000 && (dma_hw->abort & (1u << ch)); i++) {}
        }
    }
}

static void draw(const frank_crash_t *c) {
    const int cols = vid_cols(), rows = vid_rows();
    W = cols > 84 ? 80 : cols - 4;
    X0 = (cols - W) / 2;
    scr_fill(0, 0, cols, rows, ' ', A_BLUE);
    int y = rows > 30 ? 5 : 3;

    const char *title = " frank-dev ";
    scr_puts((cols - (int)strlen(title)) / 2, y, title, A_TITLE);
    y += 2;

    line_t l = {.n = 0};
    if (c->fault) {
        uint32_t addr = 0;
        bool has_addr = false;
        add(&l, "A fatal exception has occurred at ");
        hex(&l, c->pc);
        where(&l, c->pc);
        add(&l, ".");
        put(y++, l.s, A_BLUE);
        l.n = 0;
        add(&l, fault_words(c, &addr, &has_addr));
        if (has_addr) add(&l, " at "), hex(&l, addr);
        add(&l, ".");
        put(y++, l.s, A_BLUE);
    } else {
        add(&l, "A fatal error has occurred");
        if (c->lr) add(&l, ", called from "), hex(&l, c->lr), where(&l, c->lr);
        add(&l, ":");
        put(y++, l.s, A_BLUE);
        l.n = 0;
        add(&l, "  ");
        add(&l, c->message && c->message[0] ? c->message : "(no message)");
        put(y++, l.s, A_BLUE);
    }
    if (prog_current()) {
        l.n = 0;
        add(&l, "The program running was ");
        add(&l, prog_current());
        add(&l, ".");
        put(y++, l.s, A_BLUE);
    }
    y++;
    put(y++, "*  The board restarts by itself in a few seconds.", A_BLUE);
    put(y++, "*  Press RESET to restart it now.", A_BLUE);
    put(y++, "*  After the restart, bootinfo on the console tells this again.", A_BLUE);
    y++;
    put(y++, "Technical information:", A_BLUE);
    y++;
    l.n = 0;
    add(&l, c->fault ? "HardFault" : "Panic");
    add(&l, " on core ");
    num(&l, c->core);
    put(y++, l.s, A_DIM);
    if (c->fault) {
        l.n = 0;
        reg(&l, "PC", c->pc), reg(&l, "LR", c->lr), reg(&l, "SP", c->sp), reg(&l, "xPSR", c->xpsr);
        put(y++, l.s, A_DIM);
        l.n = 0;
        reg(&l, "R0", c->r[0]), reg(&l, "R1", c->r[1]), reg(&l, "R2", c->r[2]), reg(&l, "R3", c->r[3]), reg(&l, "R12", c->r12);
        put(y++, l.s, A_DIM);
        l.n = 0;
        reg(&l, "CFSR", c->cfsr), reg(&l, "HFSR", c->hfsr);
        /* the fault addresses only when the CFSR says they hold one (else
         * they read back as their own register addresses) */
        if (c->cfsr & (1u << 15)) reg(&l, "BFAR", c->bfar);
        else add(&l, "BFAR --------  ");
        if (c->cfsr & (1u << 7)) reg(&l, "MMFAR", c->mmfar);
        else add(&l, "MMFAR --------");
        put(y++, l.s, A_DIM);
    } else {
        l.n = 0;
        reg(&l, "LR", c->lr);
        put(y++, l.s, A_DIM);
    }
}

bool frank_crash_screen(const frank_crash_t *c, int seconds_left) {
    if (c->core != 0) return false;               /* core 1 is the one that shows it */
    if (seconds_left == FRANK_CRASH_SCREEN_S) {
        if (!vid_crash_text()) return false;
        silence();
        draw(c);
    }
    line_t l = {.n = 0};
    add(&l, "Restarting in ");
    num(&l, (unsigned)seconds_left);
    add(&l, seconds_left == 1 ? " second " : " seconds ");
    const int rows = vid_rows(), cols = vid_cols();
    scr_fill(0, rows - 3, cols, 1, ' ', A_BLUE);
    scr_puts((cols - l.n) / 2, rows - 3, l.s, A_BLUE);
    vid_present();
    return true;
}
#endif
