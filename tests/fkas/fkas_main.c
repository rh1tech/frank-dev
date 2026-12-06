/* fkas on the desktop: fkas IN.s OUT.o (tests/fkas/compare.sh checks it against GNU as) */
#include <stdio.h>
#include <stdlib.h>

#include "../../src/cc/fkas.h"

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: fkas IN.s OUT.o\n");
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *src = malloc((size_t)n + 1);
    if (fread(src, 1, (size_t)n, f) != (size_t)n) return 1;
    src[n] = 0;
    fclose(f);
    uint8_t *obj;
    uint32_t len;
    char *err;
    if (fkas_assemble(src, argv[1], &obj, &len, &err)) {
        fputs(err ? err : "fkas: failed\n", stderr);
        return 1;
    }
    f = fopen(argv[2], "wb");
    if (!f || fwrite(obj, 1, len, f) != len) return 1;
    fclose(f);
    return 0;
}
