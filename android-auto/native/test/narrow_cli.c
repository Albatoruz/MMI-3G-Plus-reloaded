/* narrow_cli IN.h264 OUT.h264 W H [REPEAT] : narrows a whole file, prints the time */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../narrow.h"
int main(int argc, char **argv)
{
    FILE *f; long len; unsigned char *in, *out; int r = 0, i, rep = argc > 5 ? atoi(argv[5]) : 1; clock_t t; narrow_t *n;
    if (argc < 5 || !(f = fopen(argv[1], "rb"))) { fprintf(stderr, "usage\n"); return 2; }
    fseek(f, 0, SEEK_END); len = ftell(f); rewind(f);
    in = malloc((size_t)len); out = malloc((size_t)len + 65536);
    if (!in || !out || (long)fread(in, 1, (size_t)len, f) != len) return 2;
    fclose(f); t = clock();
    for (i = 0; i < rep; i++) {
        n = narrow_new(atoi(argv[3]), atoi(argv[4]));
        if (!n) { printf("init failed (tables or size)\n"); return 1; }
        r = narrow_annexb(n, in, (int)len, out, (int)len + 65536);
        if (r < 0) { printf("ERROR: %s\n", narrow_error(n)); return 1; }
        narrow_free(n);
    }
    printf("%ld -> %d bytes, %.3f s per pass\n", len, r, (double)(clock() - t) / CLOCKS_PER_SEC / rep);
    f = fopen(argv[2], "wb"); fwrite(out, 1, (size_t)r, f); fclose(f);
    return 0;
}
