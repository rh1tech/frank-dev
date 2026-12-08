/*
 * frank-dev — the guard of a running program: a timer interrupt every 10 ms
 * that keeps the board alive while the program's own code runs, and stops it
 * on Ctrl+Break even in a loop that never calls the firmware.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Every 10 ms it also moves the programs' sound into the outputs (api/audio.c).
 *
 * The interrupt looks at where it came from (the stacked PC). Only when that is
 * in the program's code (the sections TinyCC loaded: guard_add_code) does it
 * feed the watchdog, read the keyboard and, on Ctrl+Break, change the stacked
 * PC so that the exception returns into prog_break(), which leaves the program
 * like exit(). Inside the firmware (a library call) it does nothing: the call
 * keeps the board alive itself, and a firmware hang is still the watchdog's.
 */
#include "guard.h"

#include <stdio.h>

#include "audio.h"
#include "frank/platform.h"
#ifndef FRANK_HOST
#include "hardware/irq.h"
#include "hardware/timer.h"
#endif
#include "kbd/kbd.h"
#include "net/net.h"
#include "prog.h"
#include "term/term.h"
#include "video/vid.h"

#define PERIOD_US 10000u
#define MAX_RANGES 8

static struct {
    uintptr_t lo, hi;
} ranges[MAX_RANGES];
static volatile int n_ranges;
static int alarm_num = -1;
static volatile bool active;
volatile uint32_t guard_breaks, guard_ticks, guard_feeds;

void guard_add_code(const void *p, unsigned long n) {
    if (n_ranges < MAX_RANGES) {
        ranges[n_ranges].lo = (uintptr_t)p;
        ranges[n_ranges].hi = (uintptr_t)p + n;
        n_ranges++;
    }
}

void guard_clear_code(void) { n_ranges = 0; }

static void prog_break(void) {
    term_puts("\n^C\n");
    prog_exit(-1);
}

static bool in_program(uintptr_t pc) {
    for (int i = 0; i < n_ranges; i++)
        if (pc >= ranges[i].lo && pc < ranges[i].hi) return true;
    return false;
}

#ifdef FRANK_HOST
/* the desktop build runs no programs (TinyCC makes Thumb code): no guard */
void guard_init(void) { (void)prog_break; (void)in_program; (void)alarm_num; }
#else
void __not_in_flash_func(guard_isr_c)(uint32_t *frame) {
    timer_hw->intr = 1u << alarm_num;
    timer_hw->alarm[alarm_num] = timer_hw->timerawl + PERIOD_US;
    guard_ticks++;
    audio_drain();
    if (active) net_pump_irq();
    if (!active || !in_program(frame[6])) return;
    guard_feeds++;
    frank_watchdog_feed();
    vid_present();                    /* what a busy program printed */
    frank_console_poll(NULL, NULL);   /* ~BOOT~ and the bench's keys reach a busy program too */
    kbd_poll();
    if (kbd_break() && prog_break_note()) {
        guard_breaks++;
        /* return into prog_break, in Thumb state, out of any IT block */
        frame[6] = (uint32_t)(uintptr_t)prog_break & ~1u;
        frame[7] = (frame[7] & ~0x0600FC00u) | (1u << 24);
    }
}

/* the exception frame: MSP or PSP, whichever the interrupted code used */
static void __attribute__((naked)) guard_isr(void) {
    __asm volatile(
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "b guard_isr_c\n");
}

/* "~C prog~": where the running program's code is, for a debugger
 * (add-symbol-file prog.elf -s .text ADDR) */
static void cmd_prog(const char *a) {
    (void)a;
    extern uint32_t cc_stat_read_us, cc_stat_read_n, cc_stat_read_bytes, cc_stat_realloc_us, cc_stat_realloc_n,
        cc_stat_realloc_bytes;
    extern unsigned cc_stack_used, cc_stack_peak;
    printf("prog: %s; stack: the last run %u bytes, the deepest %u\n", active ? "running" : "none",
           cc_stack_used, cc_stack_peak);
    printf("prog: guard %lu ticks, %lu in the program's code\n", (unsigned long)guard_ticks,
           (unsigned long)guard_feeds);
    printf("prog: loader reads %lu (%lu bytes) %lu us, reallocs %lu (%lu bytes) %lu us\n",
           (unsigned long)cc_stat_read_n, (unsigned long)cc_stat_read_bytes, (unsigned long)cc_stat_read_us,
           (unsigned long)cc_stat_realloc_n, (unsigned long)cc_stat_realloc_bytes, (unsigned long)cc_stat_realloc_us);
    printf("prog: compiler heap %lu KB in %u blocks (peak %lu KB), program heap %lu KB in %u blocks (peak %lu KB)\n",
           (unsigned long)(cc_heap.bytes / 1024), cc_heap.blocks, (unsigned long)(cc_heap.peak / 1024),
           (unsigned long)(prog_heap.bytes / 1024), prog_heap.blocks, (unsigned long)(prog_heap.peak / 1024));
    for (int i = 0; i < n_ranges; i++)
        printf("prog: code %08lx..%08lx (%lu bytes)\n", (unsigned long)ranges[i].lo, (unsigned long)ranges[i].hi,
               (unsigned long)(ranges[i].hi - ranges[i].lo));
}

void guard_init(void) {
    frank_console_add("prog", cmd_prog, "the running program's code ranges (for a debugger)");
    alarm_num = hardware_alarm_claim_unused(true);
    const unsigned irq = timer_hardware_alarm_get_irq_num(timer_hw, (unsigned)alarm_num);
    irq_set_exclusive_handler(irq, guard_isr);
    hw_set_bits(&timer_hw->inte, 1u << alarm_num);
    irq_set_enabled(irq, true);
    timer_hw->alarm[alarm_num] = timer_hw->timerawl + PERIOD_US;
}

#endif

void guard_start(void) { active = true; }

void guard_stop(void) {
    active = false;
    guard_clear_code();
}
