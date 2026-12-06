/* spin.c: a loop that never calls the firmware. Ctrl+C (or Ctrl+Break) stops it. */
#include <stdio.h>

int main(void)
{
    printf("spinning; Ctrl+C stops it\n");
    volatile unsigned n = 0;
    for (;;)
        n++;
    return 0;
}
