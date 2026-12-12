/*
 * frank-dev — the firmware's symbols for compiled programs, by name: what
 * TinyCC's -run binds a program to (tcc_pm_resolve_symbol), and what the ELF
 * loader will bind gcc-built objects to.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Two parts: prog.c's (printf, fopen, malloc... and the fk API: the run's own
 * versions) and the firmware's C library as it is (string, ctype, math,
 * conversions) with the ARM EABI helpers TinyCC's code calls for 64-bit and
 * double arithmetic. Programs are built -mfloat-abi=softfp like the firmware,
 * so every function here is called as the firmware calls it.
 */
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

void *memrchr(const void *s, int c, size_t n);   /* newlib's, a GNU name */
#ifdef FRANK_HOST
#define MEMRCHR                                       /* (not in macOS's C library) */
#else
#define MEMRCHR F(memrchr)
#endif

#include "prog.h"

typedef struct {
    const char *name;
    void *addr;
} sym_t;

/* the tables of the API's parts, each in its own file (X("name", function)) */
#ifdef FRANK_PLAYER                 /* (the players carry no decoders: src/media) */
#define TABLES(T) T(prog) T(audio) T(gfx) T(dev) T(net) T(tape) T(gcc295) T(thread) T(lib)
#else
#define TABLES(T) T(prog) T(audio) T(gfx) T(dev) T(net) T(tape) T(gcc295) T(thread) T(media) T(image) T(lib)
#endif
#define T(m) extern const sym_t m##_exports[]; extern const unsigned m##_exports_n;
TABLES(T)
#undef T

/* the EABI run-time helpers (the Pico SDK's, or libgcc's) */
#define AEABI(n) extern void n(void);
#define AEABI_LIST                                                                                  \
    AEABI(__aeabi_memcpy) AEABI(__aeabi_memcpy4) AEABI(__aeabi_memcpy8) AEABI(__aeabi_memmove)      \
    AEABI(__aeabi_memset) AEABI(__aeabi_ldivmod) AEABI(__aeabi_uldivmod) AEABI(__aeabi_idivmod)     \
    AEABI(__aeabi_uidivmod) AEABI(__aeabi_idiv) AEABI(__aeabi_uidiv) AEABI(__aeabi_dadd)            \
    AEABI(__aeabi_dsub) AEABI(__aeabi_dmul) AEABI(__aeabi_ddiv) AEABI(__aeabi_dcmpeq)               \
    AEABI(__aeabi_dcmplt) AEABI(__aeabi_dcmpun) AEABI(__aeabi_dcmple) AEABI(__aeabi_dcmpgt) AEABI(__aeabi_dcmpge)         \
    AEABI(__aeabi_i2d) AEABI(__aeabi_ui2d) AEABI(__aeabi_d2iz) AEABI(__aeabi_d2uiz) AEABI(__aeabi_f2d) \
    AEABI(__aeabi_d2f) AEABI(__aeabi_l2f) AEABI(__aeabi_l2d) AEABI(__aeabi_f2lz) AEABI(__aeabi_d2lz) \
    AEABI(__aeabi_lasr) AEABI(__aeabi_llsr) AEABI(__aeabi_llsl) AEABI(__aeabi_ul2f)                 \
    AEABI(__aeabi_ul2d) AEABI(__aeabi_f2ulz) AEABI(__aeabi_d2ulz) AEABI(__aeabi_lmul)
#ifdef FRANK_HOST                   /* the desktop build: no ARM run time, and no programs */
#undef AEABI_LIST
#define AEABI_LIST
#endif
AEABI_LIST
#undef AEABI

/* the C library as the firmware has it; (f) takes the function, not a macro */
#define F(f) {#f, (void *)(f)},
static const sym_t lib[] = {
    /* string */
    F(memcpy) F(memmove) F(memset) F(memcmp) F(memchr) F(strlen) F(strcpy) F(strncpy) F(strcat) F(strncat)
    F(strcmp) F(strncmp) F(strchr) F(strrchr) F(strstr) F(strspn) F(strcspn) F(strpbrk) F(strtok)
    F(strcasecmp) F(strncasecmp)
    /* ctype */
    {"isalnum", (void *)(isalnum)}, {"isalpha", (void *)(isalpha)}, {"iscntrl", (void *)(iscntrl)},
    {"isdigit", (void *)(isdigit)}, {"isgraph", (void *)(isgraph)}, {"islower", (void *)(islower)},
    {"isprint", (void *)(isprint)}, {"ispunct", (void *)(ispunct)}, {"isspace", (void *)(isspace)},
    {"isupper", (void *)(isupper)}, {"isxdigit", (void *)(isxdigit)}, {"tolower", (void *)(tolower)},
    {"toupper", (void *)(toupper)},
    /* stdlib */
    F(atoi) F(atol) F(atoll) F(atof) F(strtol) F(strtoul) F(strtoll) F(strtoull) F(strtod) F(strtof)
    F(abs) F(labs) F(llabs) F(rand) F(srand) F(qsort) F(bsearch) F(sscanf) F(vsscanf)
    /* math, double and float */
    F(sin) F(cos) F(tan) F(asin) F(acos) F(atan) F(atan2) F(sinh) F(cosh) F(tanh) F(exp) F(exp2) F(log)
    F(log2) F(log10) F(pow) F(sqrt) F(cbrt) F(hypot) F(fabs) F(floor) F(ceil) F(round) F(trunc) F(fmod)
    F(ldexp) F(frexp) F(modf) F(fmin) F(fmax)
    F(sinf) F(cosf) F(tanf) F(asinf) F(acosf) F(atanf) F(atan2f) F(expf) F(logf) F(log10f) F(powf)
    F(sqrtf) F(fabsf) F(floorf) F(ceilf) F(roundf) F(truncf) F(fmodf) F(hypotf)
    /* more of it, for the interpreters on the card (src/lang) */
    F(expm1) F(log1p) F(asinh) F(acosh) F(atanh) F(copysign) F(nextafter) F(rint) F(nearbyint) F(lround)
    F(lrint) F(llround) F(llrint) F(remainder) F(scalbn) F(fdim) F(fma)
    F(ilogb) F(logb)
    F(exp2f) F(log2f) F(sinhf) F(coshf) F(tanhf) F(cbrtf) F(copysignf) F(ldexpf) F(frexpf) F(modff)
    F(fminf) F(fmaxf) F(rintf) F(lroundf) F(nextafterf)
    /* time as the C library has it: time() is the board's clock, in its own (local) time */
    F(gmtime) F(localtime) F(gmtime_r) F(localtime_r) F(mktime) F(strftime) F(difftime) F(asctime) F(ctime)
    /* more string and conversions */
    F(strnlen) F(strerror) F(strtok_r) F(strcoll) F(strxfrm) MEMRCHR F(strsep) F(strlcpy) F(strlcat)
    F(div) F(ldiv) F(lldiv) F(rand_r)
#define AEABI(n) F(n)
    AEABI_LIST
#undef AEABI
};
#undef F

static sym_t *table;
static unsigned n_table;

static int by_name(const void *a, const void *b) { return strcmp(((const sym_t *)a)->name, ((const sym_t *)b)->name); }

static void build(void) {
    const unsigned nl = sizeof lib / sizeof lib[0];
    unsigned n = nl;
#define T(m) n += m##_exports_n;
    TABLES(T)
#undef T
    table = malloc(n * sizeof *table);
    if (!table) return;
    /* the API's first: a C library name they also have (printf...) is the run's version */
#define T(m) for (unsigned i = 0; i < m##_exports_n; i++) table[n_table++] = m##_exports[i];
    TABLES(T)
#undef T
    const unsigned napi = n_table;
    for (unsigned i = 0; i < nl; i++) {
        bool dup = false;
        for (unsigned j = 0; j < napi && !dup; j++) dup = !strcmp(table[j].name, lib[i].name);
        if (!dup) table[n_table++] = lib[i];
    }
    qsort(table, n_table, sizeof *table, by_name);
}

void *exports_lookup(const char *name) {
    if (!table) build();
    unsigned lo = 0, hi = n_table;
    while (lo < hi) {
        const unsigned mid = (lo + hi) / 2;
        const int c = strcmp(name, table[mid].name);
        if (!c) return table[mid].addr;
        if (c < 0) hi = mid;
        else lo = mid + 1;
    }
    return NULL;
}

unsigned exports_count(void) {
    if (!table) build();
    return n_table;
}
