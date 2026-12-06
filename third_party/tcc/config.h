/* frank-dev's TinyCC configuration: RP2350 (Cortex-M33), hosted by the
 * frank-dev firmware (src/cc/tcc_host.h), compiling into memory (tcc -run)
 * or into relocatable objects.
 *
 * The TinyCC sources here are DnCraptor's pico-mm core/tcc (TinyCC 0.9.27
 * with Erlend J. Sveen's Thumb-2 back end), LGPL-2.1-or-later (COPYING); their
 * host hooks are marked TCC_HOSTED (PATCHES.md). */
#ifndef FRANKDEV_TCC_CONFIG_H
#define FRANKDEV_TCC_CONFIG_H
#define TCC_VERSION "0.9.27-frankdev"
#ifndef ONE_SOURCE
#define ONE_SOURCE 1
#endif
/* the host hooks: memory, files, console, the run-time symbols */
#define TCC_HOSTED 1
#define TCC_TARGET_ARM_THUMB 1
#define TCC_ARM_EABI 1
#define TCC_ARM_VFP 1
/* No TCC_ARM_HARDFLOAT: the firmware is built -mfloat-abi=softfp, so compiled
 * code passes floating point values in core registers and calls the
 * firmware's functions (sin, printf...) directly. */
#define CONFIG_TCC_STATIC 1
/* the headers are in the firmware (src/cc/include, "rom:/include"); the run-time
 * library is the firmware itself (tcc_pm_resolve_symbol) */
#define CONFIG_TCCDIR ""
#define CONFIG_TCC_SYSINCLUDEPATHS "rom:/include"
#define CONFIG_TCC_LIBPATHS ""
#endif
