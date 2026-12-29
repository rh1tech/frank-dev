/*
 * frank-dev — the board for programs (<fk.h>): the clock, the mouse and the
 * pads, and the expansion header's pins (board.h): GPIO, PWM, I2C, SPI (in
 * software: the header's SPI block drives the SD card). A pin
 * a program takes is its own until it ends; then it goes back to an input.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <string.h>

#include "board.h"
#include "frank/input.h"
#include "frank/rtc.h"
#include "prog.h"
#include "sys/clock.h"
#ifndef FRANK_HOST
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/pwm.h"
#endif

/* ---- the clock ---- */

typedef struct {
    int year, mon, day, hour, min, sec;
} fk_time_t;

static int fk_rtc_get(fk_time_t *t) {
    frank_rtc_time_t c;
    const bool ok = clock_now(&c);
    if (t) *t = (fk_time_t){c.year, c.mon, c.day, c.hour, c.min, c.sec};
    return ok ? 0 : -1;
}

static int fk_rtc_set(const fk_time_t *t) {
    if (!t || t->year < 2000 || t->year > 2099 || t->mon < 1 || t->mon > 12 || t->day < 1 || t->day > 31 ||
        t->hour < 0 || t->hour > 23 || t->min < 0 || t->min > 59 || t->sec < 0 || t->sec > 59)
        return -1;
    const frank_rtc_time_t c = {(uint16_t)t->year, (uint8_t)t->mon, (uint8_t)t->day,
                                (uint8_t)t->hour, (uint8_t)t->min, (uint8_t)t->sec};
    return clock_set(&c) ? 0 : -1;
}

/* ---- the mouse and the pads ---- */

static int fk_mouse(int *dx, int *dy, int *wheel, int *buttons) {
    prog_service();
    int x = 0, y = 0, w = 0;
    uint8_t b = 0;
    const bool moved = frank_input_mouse(&x, &y, &w, &b);
    if (dx) *dx = x;
    if (dy) *dy = -y;   /* frank-sdk: up is +; the screen: down */
    if (wheel) *wheel = w;
    if (buttons) *buttons = b;
    return moved;
}

static unsigned fk_pad(int n) {
    prog_service();
    return frank_input_pad(n);
}

/* ---- the expansion header ---- */

#define NPINS (FRANKDEV_EXP_LAST - FRANKDEV_EXP_FIRST + 1)
enum { USE_NONE, USE_GPIO, USE_PWM, USE_I2C, USE_SPI };
static uint8_t use[NPINS];

static int idx(int pin) { return pin >= FRANKDEV_EXP_FIRST && pin <= FRANKDEV_EXP_LAST ? pin - FRANKDEV_EXP_FIRST : -1; }

/* a header pin for `what`: free, or already that */
static inline bool take(int pin, int what) {
    const int i = idx(pin);
    if (i < 0 || (use[i] != USE_NONE && use[i] != what)) return false;
    use[i] = (uint8_t)what;
    return true;
}

#if defined(FRANK_HOST) || !FRANKDEV_HAS_EXP
/* the desktop build, and a board without the header, have no pins */
static int fk_gpio_mode(int pin, int mode) { (void)pin, (void)mode; return -1; }
static void fk_gpio_write(int pin, int v) { (void)pin, (void)v; }
static int fk_gpio_read(int pin) { (void)pin; return -1; }
static int fk_pwm_start(int pin, unsigned hz, unsigned duty) { (void)pin, (void)hz, (void)duty; return -1; }
static void fk_pwm_duty(int pin, unsigned duty) { (void)pin, (void)duty; }
static void fk_pwm_stop(int pin) { (void)pin; }
static int fk_i2c_open(unsigned hz) { (void)hz; return -1; }
static int fk_i2c_write(int a, const void *b, unsigned n, int ns) { (void)a, (void)b, (void)n, (void)ns; return -1; }
static int fk_i2c_read(int a, void *b, unsigned n, int ns) { (void)a, (void)b, (void)n, (void)ns; return -1; }
static void fk_i2c_close(void) {}
static int fk_spi_open(unsigned hz, int mode) { (void)hz, (void)mode; return -1; }
static int fk_spi_transfer(const void *tx, void *rx, unsigned n) { (void)tx, (void)rx, (void)n; return -1; }
static void fk_spi_close(void) {}
void dev_prog_end(void) { memset(use, 0, sizeof use); }
#else

static void release(int pin) {
    gpio_set_function((uint)pin, GPIO_FUNC_SIO);
    gpio_set_dir((uint)pin, false);
    gpio_disable_pulls((uint)pin);
    gpio_init((uint)pin);
    use[idx(pin)] = USE_NONE;
}

enum { FK_GPIO_IN, FK_GPIO_OUT, FK_GPIO_PULLUP, FK_GPIO_PULLDOWN };

static int fk_gpio_mode(int pin, int mode) {
    if (mode < FK_GPIO_IN || mode > FK_GPIO_PULLDOWN || !take(pin, USE_GPIO)) return -1;
    gpio_init((uint)pin);
    gpio_set_dir((uint)pin, mode == FK_GPIO_OUT);
    gpio_set_pulls((uint)pin, mode == FK_GPIO_PULLUP, mode == FK_GPIO_PULLDOWN);
    return 0;
}

static void fk_gpio_write(int pin, int v) {
    const int i = idx(pin);
    if (i >= 0 && use[i] == USE_GPIO) gpio_put((uint)pin, v != 0);
}

static int fk_gpio_read(int pin) {
    const int i = idx(pin);
    return i >= 0 && use[i] == USE_GPIO ? gpio_get((uint)pin) : -1;
}

/* PWM: hz from 8 Hz to 1 MHz, duty 0..1000 (per mille) */
static void pwm_set(int pin, unsigned hz, unsigned duty) {
    const uint slice = pwm_gpio_to_slice_num((uint)pin);
    const uint32_t sys = clock_get_hz(clk_sys);
    uint32_t div16 = (uint32_t)(((uint64_t)sys * 16) / ((uint64_t)hz * 65536)) + 1;   /* 4.4 fixed point */
    if (div16 < 16) div16 = 16;
    if (div16 > 255 * 16 + 15) div16 = 255 * 16 + 15;
    uint32_t top = (uint32_t)(((uint64_t)sys * 16) / ((uint64_t)div16 * hz)) - 1;
    if (top > 65535) top = 65535;
    pwm_set_clkdiv_int_frac4(slice, (uint8_t)(div16 >> 4), (uint8_t)(div16 & 15));
    pwm_set_wrap(slice, (uint16_t)top);
    pwm_set_gpio_level((uint)pin, (uint16_t)((top + 1) * (duty > 1000 ? 1000 : duty) / 1000));
}

static int fk_pwm_start(int pin, unsigned hz, unsigned duty) {
    if (hz < 8 || hz > 1000000 || !take(pin, USE_PWM)) return -1;
    gpio_set_function((uint)pin, GPIO_FUNC_PWM);
    pwm_set(pin, hz, duty);
    pwm_set_enabled(pwm_gpio_to_slice_num((uint)pin), true);
    return 0;
}

static void fk_pwm_duty(int pin, unsigned duty) {
    const int i = idx(pin);
    if (i < 0 || use[i] != USE_PWM) return;
    const uint slice = pwm_gpio_to_slice_num((uint)pin);
    const uint32_t top = pwm_hw->slice[slice].top;
    pwm_set_gpio_level((uint)pin, (uint16_t)((top + 1) * (duty > 1000 ? 1000 : duty) / 1000));
}

static void fk_pwm_stop(int pin) {
    const int i = idx(pin);
    if (i < 0 || use[i] != USE_PWM) return;
    const uint slice = pwm_gpio_to_slice_num((uint)pin);
    /* the slice's other pin may still be a program's PWM */
    const int other = pin ^ 1, oi = idx(other);
    if (oi < 0 || use[oi] != USE_PWM) pwm_set_enabled(slice, false);
    release(pin);
}

#define UI2C (FRANKDEV_USER_I2C_INST ? i2c1 : i2c0)
static bool i2c_on;

static int fk_i2c_open(unsigned hz) {
    if (hz < 10000 || hz > 1000000) return -1;
    if (!i2c_on) {
        if (!take(FRANKDEV_USER_I2C_SDA, USE_I2C) || !take(FRANKDEV_USER_I2C_SCL, USE_I2C)) {
            if (use[idx(FRANKDEV_USER_I2C_SDA)] == USE_I2C) use[idx(FRANKDEV_USER_I2C_SDA)] = USE_NONE;
            return -1;
        }
        gpio_set_function(FRANKDEV_USER_I2C_SDA, GPIO_FUNC_I2C);
        gpio_set_function(FRANKDEV_USER_I2C_SCL, GPIO_FUNC_I2C);
        gpio_pull_up(FRANKDEV_USER_I2C_SDA);
        gpio_pull_up(FRANKDEV_USER_I2C_SCL);
        i2c_on = true;
    }
    i2c_init(UI2C, hz);
    return 0;
}

/* bytes moved, or -1 (no answer) */
static int fk_i2c_write(int addr, const void *buf, unsigned n, int nostop) {
    if (!i2c_on) return -1;
    const int r = i2c_write_timeout_us(UI2C, (uint8_t)addr, buf, n, nostop != 0, 2000 + 200 * n);
    return r < 0 ? -1 : r;
}

static int fk_i2c_read(int addr, void *buf, unsigned n, int nostop) {
    if (!i2c_on) return -1;
    const int r = i2c_read_timeout_us(UI2C, (uint8_t)addr, buf, n, nostop != 0, 2000 + 200 * n);
    return r < 0 ? -1 : r;
}

static void fk_i2c_close(void) {
    if (!i2c_on) return;
    i2c_deinit(UI2C);
    release(FRANKDEV_USER_I2C_SDA);
    release(FRANKDEV_USER_I2C_SCL);
    i2c_on = false;
}

/* SPI in software (board.h: the header's SPI block is the SD card's) */
static bool spi_on;
static int spi_mode;
static uint32_t spi_half_ns;            /* half a clock period; 0: as fast as it goes */

static inline void spi_delay(void) {
    if (spi_half_ns) busy_wait_at_least_cycles(spi_half_ns * (clock_get_hz(clk_sys) / 1000000u) / 1000u);
}

/* SPI mode 0..3, up to some 10 MHz; the chip select is the program's (fk_gpio, 33 is free for it) */
static int fk_spi_open(unsigned hz, int mode) {
    if (hz < 1000 || hz > 50000000 || mode < 0 || mode > 3) return -1;
    if (!spi_on) {
        const int pins[3] = {FRANKDEV_USER_SPI_RX, FRANKDEV_USER_SPI_SCK, FRANKDEV_USER_SPI_TX};
        for (int k = 0; k < 3; k++)
            if (!take(pins[k], USE_SPI)) {
                for (int j = 0; j < k; j++) use[idx(pins[j])] = USE_NONE;
                return -1;
            }
        gpio_init(FRANKDEV_USER_SPI_RX);
        gpio_set_dir(FRANKDEV_USER_SPI_RX, false);
        gpio_init(FRANKDEV_USER_SPI_SCK);
        gpio_set_dir(FRANKDEV_USER_SPI_SCK, true);
        gpio_init(FRANKDEV_USER_SPI_TX);
        gpio_set_dir(FRANKDEV_USER_SPI_TX, true);
        spi_on = true;
    }
    spi_mode = mode;
    spi_half_ns = hz >= 10000000 ? 0 : 500000000u / hz;
    gpio_put(FRANKDEV_USER_SPI_SCK, (mode & 2) != 0);     /* CPOL: the clock's idle level */
    return 0;
}

static uint8_t spi_byte(uint8_t out) {
    const bool cpol = spi_mode & 2, cpha = spi_mode & 1;
    uint8_t in = 0;
    for (int b = 7; b >= 0; b--) {
        if (!cpha) gpio_put(FRANKDEV_USER_SPI_TX, (out >> b) & 1);
        spi_delay();
        gpio_put(FRANKDEV_USER_SPI_SCK, !cpol);            /* the leading edge */
        if (cpha) gpio_put(FRANKDEV_USER_SPI_TX, (out >> b) & 1);
        else in = (uint8_t)(in << 1 | gpio_get(FRANKDEV_USER_SPI_RX));
        spi_delay();
        gpio_put(FRANKDEV_USER_SPI_SCK, cpol);             /* the trailing edge */
        if (cpha) in = (uint8_t)(in << 1 | gpio_get(FRANKDEV_USER_SPI_RX));
    }
    return in;
}

/* n bytes out (tx, or 0xFF when NULL) and in (into rx when not NULL) */
static int fk_spi_transfer(const void *tx, void *rx, unsigned n) {
    if (!spi_on) return -1;
    const uint8_t *t = tx;
    uint8_t *r = rx;
    for (unsigned i = 0; i < n; i++) {
        const uint8_t v = spi_byte(t ? t[i] : 0xFF);
        if (r) r[i] = v;
    }
    return (int)n;
}

static void fk_spi_close(void) {
    if (!spi_on) return;
    release(FRANKDEV_USER_SPI_RX);
    release(FRANKDEV_USER_SPI_SCK);
    release(FRANKDEV_USER_SPI_TX);
    spi_on = false;
}

void dev_prog_end(void) {
    fk_i2c_close();
    fk_spi_close();
    for (int i = 0; i < NPINS; i++)
        if (use[i] == USE_PWM) fk_pwm_stop(FRANKDEV_EXP_FIRST + i);
        else if (use[i] != USE_NONE) release(FRANKDEV_EXP_FIRST + i);
}
#endif

#define X(n, f) {n, (void *)(f)},
const struct { const char *name; void *addr; } dev_exports[] = {
    X("fk_rtc_get", fk_rtc_get) X("fk_rtc_set", fk_rtc_set) X("fk_mouse", fk_mouse) X("fk_pad", fk_pad)
    X("fk_gpio_mode", fk_gpio_mode) X("fk_gpio_write", fk_gpio_write) X("fk_gpio_read", fk_gpio_read)
    X("fk_pwm_start", fk_pwm_start) X("fk_pwm_duty", fk_pwm_duty) X("fk_pwm_stop", fk_pwm_stop)
    X("fk_i2c_open", fk_i2c_open) X("fk_i2c_write", fk_i2c_write) X("fk_i2c_read", fk_i2c_read)
    X("fk_i2c_close", fk_i2c_close) X("fk_spi_open", fk_spi_open) X("fk_spi_transfer", fk_spi_transfer)
    X("fk_spi_close", fk_spi_close)
};
#undef X
const unsigned dev_exports_n = sizeof dev_exports / sizeof dev_exports[0];
