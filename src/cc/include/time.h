/* frank-dev: <time.h>. time() is the board's clock as seconds since 1970 in
 * its own (local) time, or -1 when it is not set; clock() counts milliseconds. */
#ifndef _TIME_H
#define _TIME_H
typedef long long time_t;
typedef unsigned long clock_t;
#define CLOCKS_PER_SEC 1000
time_t time(time_t *t);
clock_t clock(void);
#endif
