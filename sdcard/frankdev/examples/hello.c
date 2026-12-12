/* hello.c: the first program. run hello.c one two */
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    printf("Hello from C on the board! argc=%d\n", argc);
    for (int i = 0; i < argc; i++)
        printf("  argv[%d] = %s\n", i, argv[i]);
    printf("Привет, Ελλάδα, ½ + ¼ = ¾\n");
    double x = 2.0;
    printf("sqrt(%g) = %.10f, sin(1) = %f\n", x, sqrt(x), sin(1.0));
    float f = 1.5f;
    printf("float %f * 3 = %f\n", f, f * 3.0f);
    long long big = 1234567890123LL;
    printf("64-bit: %lld / 7 = %lld rem %lld\n", big, big / 7, big % 7);
    char *s = malloc(64);
    strcpy(s, "malloc works");
    printf("%s, strlen %d\n", s, (int)strlen(s));
    free(s);
    return 42;
}
