/* avilive_cli IN.h264 OUT.avi VIS_W VIS_H PHONE_FPS SECONDS [FORMAT 0 avi 1 mp4 2 mp4+filler] [MP4 FRAMES]: simulates phone + player on a virtual clock */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../avilive.h"
static void lg(const char *f, ...) { va_list v; va_start(v, f); vprintf(f, v); printf("\n"); va_end(v); }
int main(int c, char **v)
{
    FILE *f = fopen(v[1], "rb"), *o = fopen(v[2], "wb"); unsigned char *d, b[32768]; long n, off = 0, r; int i, p = 0, pf = atoi(v[5]), secs = atoi(v[6]);
    long long t; char s[300]; avilive_t *a = avilive_new(atoi(v[3]), atoi(v[4]), 30, 6, lg); long sent = 0;
    if (c < 7 || !f || !o || !a) return 2;
    setvbuf(o, malloc(262144), _IOFBF, 262144);          /* the MMI's card is slow with small writes */
    if (c > 7) avilive_format(a, atoi(v[7]), c > 8 ? atol(v[8]) : 0);
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); d = malloc((size_t)n); if (fread(d, 1, (size_t)n, f) != (size_t)n) return 2;
#define NEXT() for (i = p + 3; i + 4 < n && !(d[i] == 0 && d[i+1] == 0 && d[i+2] == 1); i++) ; if (i + 4 >= n) i = (int)n; else if (d[i-1] == 0) i--
    for (t = 0; t < secs * 1000000LL; t += 5000) {
        while (p < n && sent <= t * pf / 1000000) {      /* parameter sets go out together with the next frame */
            int ty = d[p + 2] == 1 ? d[p + 3] & 31 : d[p + 4] & 31;
            NEXT(); avilive_push(a, d + p, i - p); p = i; if (ty == 1 || ty == 5) sent++;
            if (t == 0 && avilive_ready(a) && !off) { avilive_restart(a, 0); off = 0; break; }
        }
        avilive_want_key(a); avilive_tick(a, t);
        while ((r = avilive_read(a, off, b, sizeof b)) > 0) { fwrite(b, 1, (size_t)r, o); off += r; }
        if (r == 0 && c > 8) break;
        if (r != AVILIVE_WAIT) { printf("read -> %ld\n", r); return 1; }
    }
    avilive_stats(a, s, sizeof s); puts(s); printf("probe near the end -> %ld\n", avilive_read(a, avilive_size(a) - 100, b, 100));
    if (fclose(o)) { perror("write"); return 1; }
    return 0;
}
