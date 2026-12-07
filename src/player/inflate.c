/*
 * frank-dev — raw deflate (RFC 1951) undone into a buffer: the players'
 * images in frank-dev's flash (tools/mkplayer.py deflates them). After Mark
 * Adler's puff.c: canonical Huffman codes decoded a bit at a time, small
 * rather than fast (a player's 660 KB in well under a second).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "inflate.h"

#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    short count[16];      /* codes of each length */
    short symbol[288];    /* the symbols, ordered by code */
} huff_t;

/* the whole state, allocated for one call (2.5 KB, none of it kept) */
typedef struct {
    const uint8_t *in;
    size_t inlen, inpos;
    uint8_t *out;
    size_t outlen, outpos;
    uint32_t bitbuf;
    int bitcnt;
    jmp_buf fail;
    huff_t lencode, distcode;
} st_t;

static int bits(st_t *s, int need) {
    uint32_t v = s->bitbuf;
    while (s->bitcnt < need) {
        if (s->inpos == s->inlen) longjmp(s->fail, 1);
        v |= (uint32_t)s->in[s->inpos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = v >> need;
    s->bitcnt -= need;
    return (int)(v & ((1u << need) - 1));
}

static int decode(st_t *s, const huff_t *h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
        code |= bits(s, 1);
        const int count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    longjmp(s->fail, 2);
}

/* the code from the lengths; 0 complete, >0 incomplete (allowed for a single
 * distance code), <0 over-subscribed */
static int construct(huff_t *h, const short *length, int n) {
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++) h->count[length[i]]++;
    if (h->count[0] == n) return 0;
    int left = 1;
    for (int len = 1; len < 16; len++) {
        left = (left << 1) - h->count[len];
        if (left < 0) return left;
    }
    short offs[16];
    offs[1] = 0;
    for (int len = 1; len < 15; len++) offs[len + 1] = (short)(offs[len] + h->count[len]);
    for (int i = 0; i < n; i++)
        if (length[i]) h->symbol[offs[length[i]]++] = (short)i;
    return left;
}

static void put(st_t *s, uint8_t b) {
    if (s->outpos == s->outlen) longjmp(s->fail, 3);
    s->out[s->outpos++] = b;
}

static void codes(st_t *s, const huff_t *lencode, const huff_t *distcode) {
    static const short lbase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const short lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const short dbase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const short dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        int sym = decode(s, lencode);
        if (sym < 256) {
            put(s, (uint8_t)sym);
        } else if (sym == 256) {
            return;
        } else {
            sym -= 257;
            if (sym >= 29) longjmp(s->fail, 4);
            const int len = lbase[sym] + bits(s, lext[sym]);
            const int d = decode(s, distcode);
            if (d >= 30) longjmp(s->fail, 4);
            const size_t dist = (size_t)(dbase[d] + bits(s, dext[d]));
            if (dist > s->outpos) longjmp(s->fail, 5);
            for (int i = 0; i < len; i++) put(s, s->out[s->outpos - dist]);
        }
    }
}

static void stored(st_t *s) {
    s->bitbuf = 0, s->bitcnt = 0;                      /* to a byte boundary */
    if (s->inpos + 4 > s->inlen) longjmp(s->fail, 1);
    const unsigned len = s->in[s->inpos] | s->in[s->inpos + 1] << 8;
    const unsigned nlen = s->in[s->inpos + 2] | s->in[s->inpos + 3] << 8;
    s->inpos += 4;
    if (len != (~nlen & 0xFFFFu)) longjmp(s->fail, 6);
    if (s->inpos + len > s->inlen) longjmp(s->fail, 1);
    for (unsigned i = 0; i < len; i++) put(s, s->in[s->inpos++]);
}

static void fixed(st_t *s) {
    short length[288];
    int i = 0;
    for (; i < 144; i++) length[i] = 8;
    for (; i < 256; i++) length[i] = 9;
    for (; i < 280; i++) length[i] = 7;
    for (; i < 288; i++) length[i] = 8;
    construct(&s->lencode, length, 288);
    for (i = 0; i < 30; i++) length[i] = 5;
    construct(&s->distcode, length, 30);
    codes(s, &s->lencode, &s->distcode);
}

static void dynamic(st_t *s) {
    static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    huff_t *const lencode = &s->lencode, *const distcode = &s->distcode;
    short length[320];
    const int nlen = bits(s, 5) + 257, ndist = bits(s, 5) + 1, ncode = bits(s, 4) + 4;
    if (nlen > 286 || ndist > 30) longjmp(s->fail, 7);
    int i = 0;
    for (; i < ncode; i++) length[order[i]] = (short)bits(s, 3);
    for (; i < 19; i++) length[order[i]] = 0;
    if (construct(lencode, length, 19) != 0) longjmp(s->fail, 7);
    for (i = 0; i < nlen + ndist;) {
        int sym = decode(s, lencode);
        if (sym < 16) {
            length[i++] = (short)sym;
            continue;
        }
        short len = 0;
        if (sym == 16) {
            if (i == 0) longjmp(s->fail, 7);
            len = length[i - 1];
            sym = 3 + bits(s, 2);
        } else if (sym == 17) {
            sym = 3 + bits(s, 3);
        } else {
            sym = 11 + bits(s, 7);
        }
        if (i + sym > nlen + ndist) longjmp(s->fail, 7);
        while (sym--) length[i++] = len;
    }
    if (length[256] == 0) longjmp(s->fail, 7);
    const int err = construct(lencode, length, nlen);
    if (err < 0 || (err > 0 && nlen - lencode->count[0] != 1)) longjmp(s->fail, 7);
    const int derr = construct(distcode, length + nlen, ndist);
    if (derr < 0 || (derr > 0 && ndist - distcode->count[0] != 1)) longjmp(s->fail, 7);
    codes(s, lencode, distcode);
}

long inflate_raw(const uint8_t *src, size_t srclen, uint8_t *dst, size_t dstlen) {
    st_t *s = calloc(1, sizeof *s);
    if (!s) return -1;
    s->in = src, s->inlen = srclen, s->out = dst, s->outlen = dstlen;
    long r = -1;
    if (!setjmp(s->fail)) {
        int last;
        do {
            last = bits(s, 1);
            const int type = bits(s, 2);
            if (type == 0) stored(s);
            else if (type == 1) fixed(s);
            else if (type == 2) dynamic(s);
            else longjmp(s->fail, 8);
        } while (!last);
        r = (long)s->outpos;
    }
    free(s);
    return r;
}
