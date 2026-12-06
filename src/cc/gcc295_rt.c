/*
 * frank-dev — the run-time helpers gcc 2.95.3's Thumb-1 code calls (its
 * libgcc1/libgcc2 names), for programs its cc1 compiles on the board: division
 * on the M33's divider, calls through a register, 64-bit arithmetic and the
 * soft-float operations. Exported by those names (exports.c); inside the
 * firmware they are g295_*, as the firmware's own libgcc has some of the
 * names already.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Floats and doubles come in core registers, as the firmware's own (softfp)
 * calls take them; doubles low word first (the cc1 here is built so: see
 * third_party/gcc-2.95.3/PATCHES.md). A comparison returns what libgcc's did:
 * a number whose sign against 0 is the answer, false for a NaN.
 */
#include <stdint.h>

typedef long long ll;
typedef unsigned long long ull;

static int g295_divsi3(int a, int b) { return a / b; }
static int g295_modsi3(int a, int b) { return a % b; }
static unsigned g295_udivsi3(unsigned a, unsigned b) { return a / b; }
static unsigned g295_umodsi3(unsigned a, unsigned b) { return a % b; }

static ll g295_muldi3(ll a, ll b) { return a * b; }
static ll g295_divdi3(ll a, ll b) { return a / b; }
static ll g295_moddi3(ll a, ll b) { return a % b; }
static ull g295_udivdi3(ull a, ull b) { return a / b; }
static ull g295_umoddi3(ull a, ull b) { return a % b; }
static ll g295_ashldi3(ll a, int b) { return (ll)((ull)a << b); }
static ll g295_ashrdi3(ll a, int b) { return a >> b; }
static ull g295_lshrdi3(ull a, int b) { return a >> b; }
static ll g295_negdi2(ll a) { return -a; }
static int g295_cmpdi2(ll a, ll b) { return a < b ? 0 : a == b ? 1 : 2; }
static int g295_ucmpdi2(ull a, ull b) { return a < b ? 0 : a == b ? 1 : 2; }

static float g295_addsf3(float a, float b) { return a + b; }
static float g295_subsf3(float a, float b) { return a - b; }
static float g295_mulsf3(float a, float b) { return a * b; }
static float g295_divsf3(float a, float b) { return a / b; }
static float g295_negsf2(float a) { return -a; }
static int g295_eqsf2(float a, float b) { return !(a == b); }
static int g295_ltsf2(float a, float b) { return a < b ? -1 : a == b ? 0 : 1; }
static int g295_lesf2(float a, float b) { return a <= b ? (a == b ? 0 : -1) : 1; }
static int g295_gtsf2(float a, float b) { return a > b ? 1 : a == b ? 0 : -1; }
static int g295_gesf2(float a, float b) { return a >= b ? (a == b ? 0 : 1) : -1; }
static float g295_floatsisf(int a) { return (float)a; }
static int g295_fixsfsi(float a) { return (int)a; }
static unsigned g295_fixunssfsi(float a) { return (unsigned)a; }
static ll g295_fixsfdi(float a) { return (ll)a; }
static ull g295_fixunssfdi(float a) { return (ull)a; }
static float g295_floatdisf(ll a) { return (float)a; }

static double g295_adddf3(double a, double b) { return a + b; }
static double g295_subdf3(double a, double b) { return a - b; }
static double g295_muldf3(double a, double b) { return a * b; }
static double g295_divdf3(double a, double b) { return a / b; }
static double g295_negdf2(double a) { return -a; }
static int g295_eqdf2(double a, double b) { return !(a == b); }
static int g295_ltdf2(double a, double b) { return a < b ? -1 : a == b ? 0 : 1; }
static int g295_ledf2(double a, double b) { return a <= b ? (a == b ? 0 : -1) : 1; }
static int g295_gtdf2(double a, double b) { return a > b ? 1 : a == b ? 0 : -1; }
static int g295_gedf2(double a, double b) { return a >= b ? (a == b ? 0 : 1) : -1; }
static double g295_floatsidf(int a) { return (double)a; }
static int g295_fixdfsi(double a) { return (int)a; }
static unsigned g295_fixunsdfsi(double a) { return (unsigned)a; }
static ll g295_fixdfdi(double a) { return (ll)a; }
static ull g295_fixunsdfdi(double a) { return (ull)a; }
static double g295_floatdidf(ll a) { return (double)a; }
static double g295_extendsfdf2(float a) { return (double)a; }
static float g295_truncdfsf2(double a) { return (float)a; }

/* main() calls it first: the constructors, on a target without .init (COFF);
 * a C program has none */
static void g295_gccmain(void) {}

/* _call_via_rX: a call through a register from Thumb-1 code (bl here, bx there) */
#ifndef FRANK_HOST
#define VIA(r) ".global g295_call_via_" #r "\n.type g295_call_via_" #r ", %function\n.thumb_func\ng295_call_via_" #r ":\n bx " #r "\n"
__asm__(".syntax unified\n.thumb\n.text\n.align 1\n" VIA(r0) VIA(r1) VIA(r2) VIA(r3) VIA(r4) VIA(r5) VIA(r6) VIA(r7)
        VIA(r8) VIA(r9) VIA(sl) VIA(fp) VIA(ip));
#define VIADECL(r) extern void g295_call_via_##r(void);
VIADECL(r0) VIADECL(r1) VIADECL(r2) VIADECL(r3) VIADECL(r4) VIADECL(r5) VIADECL(r6) VIADECL(r7)
VIADECL(r8) VIADECL(r9) VIADECL(sl) VIADECL(fp) VIADECL(ip)
#else
/* the desktop build runs no Thumb code: the names only */
#define VIADECL(r) static void g295_call_via_##r(void) {}
VIADECL(r0) VIADECL(r1) VIADECL(r2) VIADECL(r3) VIADECL(r4) VIADECL(r5) VIADECL(r6) VIADECL(r7)
VIADECL(r8) VIADECL(r9) VIADECL(sl) VIADECL(fp) VIADECL(ip)
#endif

#define X(n, f) {n, (void *)(f)},
const struct { const char *name; void *addr; } gcc295_exports[] = {
    X("__divsi3", g295_divsi3) X("__modsi3", g295_modsi3)
    X("__udivsi3", g295_udivsi3) X("__umodsi3", g295_umodsi3) X("__muldi3", g295_muldi3)
    X("__divdi3", g295_divdi3) X("__moddi3", g295_moddi3) X("__udivdi3", g295_udivdi3)
    X("__umoddi3", g295_umoddi3) X("__ashldi3", g295_ashldi3) X("__ashrdi3", g295_ashrdi3)
    X("__lshrdi3", g295_lshrdi3) X("__negdi2", g295_negdi2) X("__cmpdi2", g295_cmpdi2)
    X("__ucmpdi2", g295_ucmpdi2) X("__addsf3", g295_addsf3) X("__subsf3", g295_subsf3) X("__mulsf3", g295_mulsf3)
    X("__divsf3", g295_divsf3) X("__negsf2", g295_negsf2) X("__floatsisf", g295_floatsisf)
    X("__fixsfsi", g295_fixsfsi) X("__fixunssfsi", g295_fixunssfsi) X("__fixsfdi", g295_fixsfdi)
    X("__fixunssfdi", g295_fixunssfdi) X("__floatdisf", g295_floatdisf) X("__eqsf2", g295_eqsf2)
    X("__nesf2", g295_eqsf2) X("__ltsf2", g295_ltsf2) X("__lesf2", g295_lesf2) X("__gtsf2", g295_gtsf2)
    X("__gesf2", g295_gesf2) X("__adddf3", g295_adddf3) X("__subdf3", g295_subdf3) X("__muldf3", g295_muldf3)
    X("__divdf3", g295_divdf3) X("__negdf2", g295_negdf2) X("__floatsidf", g295_floatsidf)
    X("__fixdfsi", g295_fixdfsi) X("__fixunsdfsi", g295_fixunsdfsi) X("__fixdfdi", g295_fixdfdi)
    X("__fixunsdfdi", g295_fixunsdfdi) X("__floatdidf", g295_floatdidf) X("__extendsfdf2", g295_extendsfdf2)
    X("__truncdfsf2", g295_truncdfsf2) X("__eqdf2", g295_eqdf2) X("__nedf2", g295_eqdf2) X("__ltdf2", g295_ltdf2)
    X("__ledf2", g295_ledf2) X("__gtdf2", g295_gtdf2) X("__gedf2", g295_gedf2)
    X("_call_via_r0", g295_call_via_r0) X("_call_via_r1", g295_call_via_r1) X("_call_via_r2", g295_call_via_r2)
    X("_call_via_r3", g295_call_via_r3) X("_call_via_r4", g295_call_via_r4) X("_call_via_r5", g295_call_via_r5)
    X("_call_via_r6", g295_call_via_r6) X("_call_via_r7", g295_call_via_r7) X("_call_via_r8", g295_call_via_r8)
    X("_call_via_r9", g295_call_via_r9) X("_call_via_sl", g295_call_via_sl) X("_call_via_fp", g295_call_via_fp)
    X("_call_via_ip", g295_call_via_ip) X("__gccmain", g295_gccmain) X("__main", g295_gccmain)
};
#undef X
const unsigned gcc295_exports_n = sizeof gcc295_exports / sizeof gcc295_exports[0];
