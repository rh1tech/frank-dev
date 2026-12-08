/*
 * frank-dev — the tape input for programs (<fk.h> fk_tape_*): GPIO22, a
 * cassette's signal squared by a CD4069 (board.h). Every edge's time since
 * the last one goes into a ring, from the pin's interrupt; a program reads
 * the pulses and decodes them (a ZX Spectrum's tones, a Commodore's...).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdlib.h>
#include <string.h>

#include "frank/platform.h"

#include "board.h"
/* no tape input: the desktop build, a board without one */
#if defined(FRANK_HOST) || !FRANKDEV_HAS_TAPE
#define NO_TAPE 1
#else
#define NO_TAPE 0
#endif
#include "pico/stdlib.h"
#include "prog.h"
#ifndef FRANK_HOST
#include "hardware/gpio.h"
#include "hardware/irq.h"
#endif

#define RING 1024               /* pulses; read them often (a fast tape gives 8000 a second) */
static uint32_t *ring;          /* microseconds, bit 31: the level the pulse had; SRAM while open */
static volatile uint32_t head;
static uint32_t tail, last_us;
static volatile uint32_t lost;
static bool open_;

#if !NO_TAPE
static void __not_in_flash_func(edge)(void) {
    if (!(gpio_get_irq_event_mask(FRANKDEV_TAPE_IN) & (GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL))) return;
    gpio_acknowledge_irq(FRANKDEV_TAPE_IN, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL);
    const uint32_t now = time_us_32();
    const uint32_t was = !gpio_get(FRANKDEV_TAPE_IN);   /* the level before this edge */
    uint32_t d = now - last_us;
    last_us = now;
    if (d > 0x7FFFFFFFu) d = 0x7FFFFFFFu;
    if (head - tail < RING) ring[head % RING] = d | was << 31, head++;
    else lost++;
}
#endif

static int fk_tape_open(void) {
#if NO_TAPE
    (void)last_us, (void)open_;
    return -1;
#else
    if (open_) return 0;
    if (!ring) ring = frank_sram_malloc(RING * sizeof *ring);
    if (!ring) return -1;
    head = tail = lost = 0;
    gpio_init(FRANKDEV_TAPE_IN);
    gpio_set_dir(FRANKDEV_TAPE_IN, false);
    last_us = time_us_32();
    gpio_add_raw_irq_handler(FRANKDEV_TAPE_IN, edge);
    gpio_set_irq_enabled(FRANKDEV_TAPE_IN, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);
    irq_set_enabled(IO_IRQ_BANK0, true);
    open_ = true;
    return 0;
#endif
}

static void fk_tape_close(void) {
#if !NO_TAPE
    if (!open_) return;
    gpio_set_irq_enabled(FRANKDEV_TAPE_IN, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, false);
    gpio_remove_raw_irq_handler(FRANKDEV_TAPE_IN, edge);
    open_ = false;
    free(ring);
    ring = NULL;
#endif
}

/* up to n pulses: each the microseconds between two edges, bit 31 the level
 * it had (1 high); the number read */
static int fk_tape_read(unsigned *pulses, int n) {
    prog_service();
    int k = 0;
    while (ring && k < n && tail != head) pulses[k++] = ring[tail++ % RING];
    return k;
}

static int fk_tape_level(void) {
#if NO_TAPE
    return 0;
#else
    return gpio_get(FRANKDEV_TAPE_IN);
#endif
}

static unsigned fk_tape_lost(void) { return lost; }

void tape_prog_end(void) { fk_tape_close(); }

#define X(n, f) {n, (void *)(f)},
const struct { const char *name; void *addr; } tape_exports[] = {
    X("fk_tape_open", fk_tape_open) X("fk_tape_close", fk_tape_close) X("fk_tape_read", fk_tape_read)
    X("fk_tape_level", fk_tape_level) X("fk_tape_lost", fk_tape_lost)
};
#undef X
const unsigned tape_exports_n = sizeof tape_exports / sizeof tape_exports[0];
