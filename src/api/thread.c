/*
 * frank-dev — threads for programs (<fk.h> fk_thread_*): PicoMite V8's
 * THREAD START, written here afresh for C. A function runs alongside the
 * main program with its own stack; the threads share the processor where a
 * program waits (fk_yield, fk_sleep_ms, fk_gfx_vsync, fk_key_wait give way at
 * once; fk_key_get after a turn of 10 ms) and at fk_thread_yield(), never
 * inside a library call's work, so the firmware is never entered twice and
 * the threads need no locks between those points.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A switch saves the callee-saved registers (r4-r11, lr, sp, s16-s31) of
 * the thread that gives way and loads the next one's, with MSPLIM set for
 * its stack. A thread's stack comes from the program's heap (the PSRAM for
 * a big one): it goes when the program ends, however it ends.
 */
#include <stdint.h>
#include <string.h>

#include "frank/platform.h"
#include "prog.h"
#include "thread.h"
#ifndef FRANK_HOST
#include "pico/stdlib.h"
#endif

#define NTHREAD 8               /* 0 is the main program */
#define MIN_STACK 2048u

typedef struct {
    uint32_t r[10];             /* r4-r11, sp, lr */
    uint32_t s[16];             /* s16-s31 */
    uint32_t limit;             /* MSPLIM for its stack */
} ctx_t;

typedef struct {
    ctx_t ctx;
    void (*fn)(void *);
    void *arg;
    uint8_t *stack;
    uint8_t state;              /* 0 free, 1 runnable, 2 ended */
} thread_t;

static thread_t th[NTHREAD];
static int cur;                 /* the running one */
static int n_live;              /* threads besides the main program */
static uint32_t slice_start;

#ifndef FRANK_HOST
/* save into from, load to (r0, r1); returns into to's lr */
void __attribute__((naked, noinline)) thread_switch(ctx_t *from, ctx_t *to) {
    __asm volatile(
        "mov r2, sp\n"
        "stmia r0!, {r4-r11}\n"
        "str r2, [r0], #4\n"
        "str lr, [r0], #4\n"
        "vstmia r0!, {s16-s31}\n"
        "mrs r2, msplim\n"
        "str r2, [r0]\n"
        "movs r2, #0\n"
        "msr msplim, r2\n"          /* (off while sp moves: either stack may be the lower) */
        "ldmia r1!, {r4-r11}\n"
        "ldr r2, [r1], #4\n"
        "mov sp, r2\n"
        "ldr lr, [r1], #4\n"
        "vldmia r1!, {s16-s31}\n"
        "ldr r2, [r1]\n"
        "msr msplim, r2\n"
        "bx lr\n");
}

static void thread_end(void);
/* a new thread starts here (its lr), on its own stack */
static void __attribute__((noreturn)) thread_entry(void) {
    thread_t *t = &th[cur];
    t->fn(t->arg);
    thread_end();
    for (;;) {}
}
#else
static void thread_switch(ctx_t *from, ctx_t *to) { (void)from, (void)to; }
#endif

/* the next runnable one after `cur`, or cur */
static int next_runnable(void) {
    for (int k = 1; k <= NTHREAD; k++) {
        const int i = (cur + k) % NTHREAD;
        if (th[i].state == 1) return i;
    }
    return cur;
}

void thread_yield(void) {
    if (!n_live) return;
    const int to = next_runnable();
    if (to == cur) return;
    const int from = cur;
    cur = to;
#ifndef FRANK_HOST
    slice_start = time_us_32();
#endif
    thread_switch(&th[from].ctx, &th[to].ctx);
}

/* at a program's wait: a turn is up after 10 ms */
void thread_tick(void) {
#ifndef FRANK_HOST
    if (n_live && time_us_32() - slice_start >= 10000u) thread_yield();
#endif
}

static void thread_end(void) {
    th[cur].state = 2;
    n_live--;
    const int to = next_runnable();       /* there is always one: the main program waits for none, but runs */
    const int from = cur;
    cur = to;
    thread_switch(&th[from].ctx, &th[to].ctx);     /* never back here */
}

static int fk_thread_start(void (*fn)(void *), void *arg, unsigned stack) {
    if (!fn) return -1;
    if (!th[0].state) th[0].state = 1;    /* the main program: thread 0 */
    int i = 1;
    while (i < NTHREAD && th[i].state == 1) i++;
    if (i == NTHREAD) return -1;
    if (stack < MIN_STACK) stack = MIN_STACK;
    stack = (stack + 7) & ~7u;
    uint8_t *s = heap_alloc(&prog_heap, stack + 8);
    if (!s) return -1;
    thread_t *t = &th[i];
    if (t->stack) heap_free(&prog_heap, t->stack);
    memset(t, 0, sizeof *t);
    t->fn = fn, t->arg = arg, t->stack = s, t->state = 1;
    const uint32_t top = ((uint32_t)(uintptr_t)s + stack) & ~7u;
    t->ctx.r[8] = top;                                       /* sp */
#ifndef FRANK_HOST
    t->ctx.r[9] = (uint32_t)(uintptr_t)thread_entry;         /* lr: Thumb (bit 0 set by the compiler) */
#endif
    t->ctx.limit = (uint32_t)(uintptr_t)s + 64;
    n_live++;
    return i;
}

static void fk_thread_yield(void) {
    prog_service();
    thread_yield();
}

static int fk_thread_alive(int id) { return id >= 0 && id < NTHREAD && th[id].state == 1; }

static void fk_thread_join(int id) {
    while (fk_thread_alive(id) && id != cur) fk_thread_yield();
}

static void fk_thread_exit(void) {
    if (cur == 0) prog_exit(0);           /* the main program's exit is the program's */
#ifndef FRANK_HOST
    thread_end();
#endif
}

static int fk_thread_self(void) { return cur; }

/* the program ended (its heap, with the stacks, goes next) */
void thread_prog_end(void) {
    memset(th, 0, sizeof th);
    cur = 0, n_live = 0;
}

#define X(n, f) {n, (void *)(f)},
const struct { const char *name; void *addr; } thread_exports[] = {
    X("fk_thread_start", fk_thread_start) X("fk_thread_yield", fk_thread_yield) X("fk_thread_alive", fk_thread_alive)
    X("fk_thread_join", fk_thread_join) X("fk_thread_exit", fk_thread_exit) X("fk_thread_self", fk_thread_self)
};
#undef X
const unsigned thread_exports_n = sizeof thread_exports / sizeof thread_exports[0];
