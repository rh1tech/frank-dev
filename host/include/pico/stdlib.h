/* frank-dev's desktop build: frank-sdk's host pico/stdlib.h and a few more */
#pragma once
#include_next <pico/stdlib.h>
static inline void busy_wait_us_32(uint32_t us) { usleep(us); }
static inline void __dsb(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void __isb(void) {}
static inline void stdio_flush(void) { fflush(stdout); }
