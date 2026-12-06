/* included before every file: what frank-dev's C library lacks, as SDLPoP
 * and frank-prince use it */
#pragma once
#ifndef __ASSEMBLER__
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define alloca __builtin_alloca
#define log2f(x) (logf(x) * 1.44269504f)
#define perror(s) printf("%s: error\n", (s))
#define strtoimax(a, b, c) strtoll(a, b, c)
int fscanf(FILE *f, const char *fmt, ...);
#define getenv(n) ((char *)0)
/* SDLPoP measures PRINCE.EXE with fstat(fileno(f)): the FILE itself goes through */
#define fileno(f) ((int)(f))
struct stat;
int fstat(int fd, struct stat *st);
#include <string.h>
static inline size_t strnlen(const char *s, size_t n) {
    size_t i = 0;
    while (i < n && s[i]) i++;
    return i;
}
#define strerror(e) ((void)(e), "error")
#endif
