/* frank-dev: <sys/stat.h>, files on the card */
#ifndef _SYS_STAT_H
#define _SYS_STAT_H
struct stat {
    long st_size;
    int st_mode;            /* S_IFDIR or S_IFREG */
    long long st_mtime;     /* seconds since 1970, the card's local time */
};
#define S_IFDIR 0040000
#define S_IFREG 0100000
#define S_IFMT 0170000
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
int stat(const char *path, struct stat *st);   /* 0, or -1: no such file */
int mkdir(const char *path, int mode);         /* the mode is ignored (FAT) */
#endif
