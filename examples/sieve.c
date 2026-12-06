/* sieve.c: primes below N, and how long it takes. run sieve.c 1000000 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 1000000;
    char *composite = calloc(n + 1, 1);
    if (!composite) {
        printf("not enough memory for %d\n", n);
        return 1;
    }
    clock_t t0 = clock();
    int count = 0;
    for (int i = 2; i <= n; i++) {
        if (composite[i]) continue;
        count++;
        for (long long j = (long long)i * i; j <= n; j += i)
            composite[j] = 1;
    }
    clock_t t1 = clock();
    printf("%d primes below %d in %lu ms\n", count, n, (unsigned long)(t1 - t0));
    return 0;
}
