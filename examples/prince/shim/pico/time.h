#pragma once
#include "../frank_prince.h"
#include <stdbool.h>
static inline uint32_t time_us_32(void) { return (uint32_t)fk_time_us(); }
static inline uint64_t time_us_64(void) { return fk_time_us(); }
void sleep_ms(uint32_t ms);
void sleep_us(uint64_t us);
static inline void tight_loop_contents(void) {}
#include "../hardware/gpio.h"
