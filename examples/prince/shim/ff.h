/* FatFs, as frank-prince used it: a file is the C library's FILE, f_stat is stat() */
#pragma once
#include <stdio.h>
#include <sys/stat.h>
typedef FILE FIL;
typedef unsigned int UINT;
typedef unsigned long FSIZE_t;
typedef int FRESULT;
#define FR_OK 0
#define AM_DIR 0x10
typedef struct { unsigned long fsize; unsigned char fattrib; } FILINFO;
FSIZE_t f_size(FIL *f);
static inline FRESULT f_stat(const char *path, FILINFO *fi) {
    struct stat st;
    if (stat(path, &st)) return 4;               /* FR_NO_FILE */
    fi->fsize = (unsigned long)st.st_size, fi->fattrib = S_ISDIR(st.st_mode) ? AM_DIR : 0;
    return FR_OK;
}
