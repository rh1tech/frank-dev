/*
 * frank-dev — raw deflate undone into a buffer (inflate.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* src[srclen] (raw deflate, no zlib header) into dst[dstlen]: the bytes
 * written, or -1 if the data is broken or does not fit */
long inflate_raw(const uint8_t *src, size_t srclen, uint8_t *dst, size_t dstlen);
