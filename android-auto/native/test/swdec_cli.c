/* Software decoder check: swdec FILE.h264 [OUT.yuv | -] [LOOPS]
 * "-" = speed only. Prints frames, ms per frame (CPU time) and an Adler-type checksum of all pictures. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../swdec/h264bsd_decoder.h"
#ifdef PCSAMPLE
#include "pcsample.h"
#endif
int main(int c, char **v)
{
    FILE *f, *o = 0; long n; u8 *b, *keep, *p, *pic; storage_t *s; u32 used, id, idr, err, w = 0, h = 0, nerr = 0, a = 1, d = 0;
    int r, frames = 0, loops, l, sum; clock_t t = 0, t0; long worst = 0, one = 0;
    if (c < 2 || !(f = fopen(v[1], "rb"))) return 2;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
    b = malloc(n + 8); keep = malloc(n + 8); if (!b || !keep || fread(b, 1, n, f) != (size_t)n) return 3;
    fclose(f); memcpy(keep, b, n);
    sum = c > 2; if (c > 2 && strcmp(v[2], "-")) o = fopen(v[2], "wb");
    if (c > 2 && !strcmp(v[2], "-")) sum = 0;
    loops = c > 3 ? atoi(v[3]) : 1;
    if (c > 4 && !strcmp(v[4], "nodeblock")) h264bsd_skip_deblock = 1;   /* swdec FILE - LOOPS nodeblock */
#ifdef PCSAMPLE
    pcs_start();
#endif
    for (l = 0; l < loops; l++) {
        long left = n; p = b; memcpy(b, keep, n);      /* the decoder edits its input */
        s = h264bsdAlloc(); if (!s || h264bsdInit(s, 1)) return 4;
        while (left > 0) {
            t0 = clock(); r = h264bsdDecode(s, p, left, 0, &used); t0 = clock() - t0; t += t0; one += t0;
            p += used; left -= used;
            if (r == H264BSD_HDRS_RDY) { w = h264bsdPicWidth(s) * 16; h = h264bsdPicHeight(s) * 16; }
            else if (r == H264BSD_PIC_RDY) {
                while ((pic = h264bsdNextOutputPicture(s, &id, &idr, &err))) {
                    u32 i; frames++; nerr += err;
                    if (sum) for (i = 0; i < w * h * 3 / 2; i++) { a += pic[i]; d += a; }
                    if (o && (c <= 5 || frames == atoi(v[5]))) fwrite(pic, 1, w * h * 3 / 2, o);   /* arg 5: only picture N */
                }
                if (one > worst) worst = one;
                one = 0;
            } else if (r >= H264BSD_ERROR) { nerr++; if (!used) break; }
        }
        h264bsdShutdown(s); h264bsdFree(s);
    }
#ifdef PCSAMPLE
    pcs_dump("/mnt/ssh/pcs.bin");
#endif
    printf("%lux%lu, %d frames, %.2f ms per frame, worst %.1f ms, errors %lu, sum %08lx\n", (unsigned long)w, (unsigned long)h, frames,
           t * 1000.0 / CLOCKS_PER_SEC / (frames ? frames : 1), worst * 1000.0 / CLOCKS_PER_SEC, (unsigned long)nerr, (unsigned long)(a ^ (d << 7)));
    return 0;
}
