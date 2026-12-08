/*
 * frank-dev — the pins frank-sdk's board files do not carry. On M2 they are
 * the FRANK PGA's own (boards/m2.yaml covers the Murmulator 2 family): from
 * the schematic, murmulator/hardware/frank_pga, net names in brackets, and
 * frank-sdk's boards/fleet/pga.yaml where it has them. On the other boards
 * (a firmware made for them: the players) there is no expansion header, no
 * ESP-01 and no RTC on pins of our own: those parts say they are missing;
 * the clock is the board's (frank-sdk's frank_rtc_init_board), the tape
 * input the board file's where it has one.
 *
 * FRANKDEV_HAS_RTC_PINS, _EXP, _ESP, _TAPE: 1 where the board has them.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#ifndef FRANK_HOST
#include "pico.h"   /* the board's header: FRANK_TARGET_<id>, FRANK_TAPE_IN */
#endif

#if FRANK_TARGET_M2 || defined(FRANK_HOST)
#define FRANKDEV_HAS_RTC_PINS 1
#define FRANKDEV_HAS_EXP 1
#define FRANKDEV_HAS_ESP 1
#define FRANKDEV_HAS_TAPE 1

/* the DS3231 (M28_RT_SDA, M29_RT_SCL): I2C0 */
#define FRANKDEV_RTC_I2C_INST 0
#define FRANKDEV_RTC_I2C_SDA 28
#define FRANKDEV_RTC_I2C_SCL 29

/* the expansion header (M31..M35_EX_GPIO); GPIO20, 21, 26, 27 reach it too but
 * are the NES pad's, so programs get these five */
#define FRANKDEV_EXP_PINS {31, 32, 33, 34, 35}
#define FRANKDEV_EXP_FIRST 31
#define FRANKDEV_EXP_LAST 35
/* on them: I2C1 (SDA 34, SCL 35; the RTC has I2C0). SPI is in software on
 * 32 (MISO), 34 (SCK), 35 (MOSI): the header's SPI function is SPI0's, and
 * the SD card's driver (sd_spi, SPI mode) runs on SPI0 (GPIO4-7), so a
 * program must not touch that block. */
#define FRANKDEV_USER_I2C_INST 1
#define FRANKDEV_USER_I2C_SDA 34
#define FRANKDEV_USER_I2C_SCL 35
#define FRANKDEV_USER_SPI_RX 32
#define FRANKDEV_USER_SPI_CS 33
#define FRANKDEV_USER_SPI_SCK 34
#define FRANKDEV_USER_SPI_TX 35

/* the ESP-01S (M38_ES_RX: the module's RX, the MCU's TX; M39_ES_TX; M36_ES_RST;
 * M24_ES_GPIO0, M23_ES_GPIO2 through 1K): UART1 through FUNCSEL 11 (UART aux) */
#define FRANKDEV_ESP_TX 38
#define FRANKDEV_ESP_RX 39
#define FRANKDEV_ESP_RST 36
#define FRANKDEV_ESP_GPIO0 24
#define FRANKDEV_ESP_GPIO2 23

/* the tape input (M22_TP_IN): a CD4069 squarer, a digital level */
#define FRANKDEV_TAPE_IN 22

#else   /* another board */
#define FRANKDEV_HAS_RTC_PINS 0
#define FRANKDEV_HAS_EXP 0
#define FRANKDEV_EXP_FIRST 0   /* (no header: dev.c refuses every pin) */
#define FRANKDEV_EXP_LAST 0
#define FRANKDEV_HAS_ESP 0
#ifdef FRANK_TAPE_IN
#define FRANKDEV_HAS_TAPE 1
#define FRANKDEV_TAPE_IN FRANK_TAPE_IN
#else
#define FRANKDEV_HAS_TAPE 0
#endif
#endif
