/*
 * frank-dev's desktop build: FatFs's f_gets and f_printf, which frank-sdk's
 * host FatFs (ff_host.c) leaves out.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdarg.h>
#include <stdio.h>

#include "ff.h"


TCHAR *f_gets(TCHAR *buff, int len, FIL *fp) {
    int n = 0;
    UINT r;
    char c;
    while (n < len - 1 && f_read(fp, &c, 1, &r) == FR_OK && r == 1) {
        buff[n++] = c;
        if (c == '\n') break;
    }
    buff[n] = 0;
    return n ? buff : NULL;
}

int f_printf(FIL *fp, const TCHAR *fmt, ...) {
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    UINT w;
    if (n < 0 || f_write(fp, b, (UINT)(n < (int)sizeof b ? n : (int)sizeof b - 1), &w) != FR_OK) return -1;
    return (int)w;
}

