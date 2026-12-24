/* PC: the round film against the plain one: ringtest IN.h264 PICTURES. A pretend player follows the index; every picture must be the same as in the plain film. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../avilive.h"
static void lg(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
static unsigned be(const unsigned char *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static unsigned char *find(unsigned char *h, int n, const char *t) { int i; for (i = 0; i + 4 < n; i++) if (!memcmp(h + i, t, 4)) return h + i + 4; return 0; }
#define S avilive_sample
#define PLAIN (1966080000L / S)
int main(int c, char **v)
{
    static unsigned char d[30000000], h[200000], w[2][262144], x[70000]; FILE *f = fopen(v[1], "rb"); int n = (int)fread(d, 1, sizeof d, f), p = 0, k, hn = 0, bad = 0, wrap = 0; long N = atol(v[2]), i, waits = 0, big = 0, base = 0; long long t = 0; setvbuf(stdout, 0, _IONBF, 0);
    avilive_t *a[2]; unsigned char *co, *sc, *sz; long nc, r; unsigned old = 0;
    if (c > 3) avilive_sample = atol(v[3]);       /* ringtest IN.h264 PICTURES [BYTES_PER_PICTURE] */
    a[0] = avilive_new(800, 480, 30, 4, lg); a[1] = avilive_new(800, 480, 30, 4, lg);
    avilive_format(a[0], AVILIVE_MP4, 0); avilive_format(a[1], AVILIVE_MP4R, 0);
#define STEP { int q = p + 4; while (q + 4 < n && !(d[q] == 0 && d[q + 1] == 0 && d[q + 2] == 0 && d[q + 3] == 1)) q++; if (q + 4 >= n) q = n; { int j; for (j = 0; j < 2; j++) avilive_push(a[j], d + p, q - p); } p = q; if (p >= n) p = 0; }
    while (!avilive_ready(a[1])) STEP
    for (k = 0; k < 2; k++) avilive_restart(a[k], 0);
    while ((r = avilive_read(a[1], hn, h + hn, 4096)) > 0 && hn + 8192 < (int)sizeof h && !find(h, hn, "mdat")) hn += r;
    hn += r > 0 ? r : 0; co = find(h, hn, "stco"); sc = find(h, hn, "stsc"); sz = find(h, hn, "stsz"); nc = be(co + 4);
    printf("index %ld entries, %u pictures each, %u pictures, file %ld KB\n", nc, be(sc + 12), be(sz + 8), avilive_size(a[1]) / 1024);
    if (nc * be(sc + 12) != be(sz + 8) || be(sz + 4) != S) bad++;
    if (avilive_read(a[1], avilive_size(a[1]) - 100, x, 100) != 0) { bad++; puts("FAIL look at the end"); }
    { unsigned char q[2000]; int m = 0; while (m < 1900 && !find(q, m, "mdat")) m += (int)avilive_read(a[0], m, q + m, 1); base = (long)(find(q, m, "mdat") - q); }
    for (i = 0; i < N && bad < 5; i++) {
        long off = (long)be(co + 8 + 4 * (i / 64)) + (i % 64) * S, got, plain = base + i * S; if (off < (long)old) wrap++; old = (unsigned)off;
        for (k = 0; k < 2; k++) {
            if (!k && i >= PLAIN) continue;
            for (got = 0; got < S; ) {
                r = avilive_read(a[k], (k ? off : plain) + got, w[k] + got, S - got < 5000 ? S - got : 5000 + (i * 977 + got) % 40000 > S - got ? S - got : 5000 + (i * 977 + got) % 40000);
                if (r == AVILIVE_WAIT) { waits++; t += 5000; if (avilive_waiting(a[1]) < 2) STEP avilive_want_key(a[0]); avilive_want_key(a[1]); avilive_tick(a[0], t); avilive_tick(a[1], t); continue; }
                if (r <= 0) { printf("FAIL picture %ld film %d: %ld\n", i, k, r); bad++; break; }
                got += r;
            }
        }
        if (i < PLAIN && memcmp(w[0], w[1], S)) { printf("FAIL picture %ld differs\n", i); bad++; }
        if (be(w[1]) > S) { printf("FAIL picture %ld: no picture\n", i); bad++; }
        /* now and then: read on past the picture, and a little back, as a buffering player does */
        if (i % 50 == 49) { r = avilive_read(a[1], off + S, x, sizeof x); if (r != AVILIVE_WAIT && r <= 0) { printf("FAIL reading on at %ld: %ld\n", i, r); bad++; } r = avilive_read(a[1], off, x, 4096); if (r != 4096 || memcmp(x, w[1], 4096)) { printf("FAIL back at %ld\n", i); bad++; } }
        if (off > big) big = off;
    }
    printf("%ld pictures = %.0f minutes, %d times round, highest position %ld MB, waits %ld\nRESULT %s\n", i, i / 1800.0, wrap, big / 1048576, waits, bad ? "FAILED" : "all ok"); return bad != 0;
}
