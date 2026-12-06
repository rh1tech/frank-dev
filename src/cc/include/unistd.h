/* frank-dev: <unistd.h>, a little of it */
#ifndef _UNISTD_H
#define _UNISTD_H
#include <stddef.h>
int unlink(const char *path);      /* remove() */
int rmdir(const char *path);
int access(const char *path, int mode);   /* 0 when it exists */
#define F_OK 0
#define R_OK 4
#define W_OK 2
#define X_OK 1
unsigned sleep(unsigned seconds);
int usleep(unsigned long us);
#endif
