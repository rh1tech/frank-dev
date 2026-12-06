/* bad.c: a compile error, to see how errors are shown. */
#include <stdio.h>

int main(void)
{
    int x = 1
    printf("%d\n", x);
    return undefined_thing;
}
