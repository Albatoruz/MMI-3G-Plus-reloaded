/* Our decoder against FFmpeg: every picture must be the same, byte for byte.
 *   test_avc FILE.h264 REFERENCE.yuv    (planar 4:2:0, made by ffmpeg from the same file) */
#include "cp_avc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int main(int c, char **v)
{
    FILE *f, *r; unsigned char *b, *line; long n, i, a = 0; int slice = 0, in = 0, out = 0, wrong = 0, errs = 0; struct cp_avc *d; struct cp_avc_pic p; clock_t t = 0, t0;
    if (c < 3 || !(f = fopen(v[1], "rb")) || !(r = fopen(v[2], "rb"))) { printf("RESULT: FAIL (test files missing)\n"); return 1; }
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc(n); line = malloc(4096);
    if (!b || !line || fread(b, 1, n, f) != (size_t)n || !(d = cp_avc_open(800, 480))) { printf("RESULT: FAIL (start)\n"); return 1; }
    for (i = 0; i <= n; i++) {
        int st = i + 3 < n && !b[i] && !b[i + 1] && b[i + 2] == 1, ty = st ? b[i + 3] & 31 : 0;
        if (i == n || (st && slice && (ty != 1 && ty != 5 ? 1 : b[i + 4] & 0x80))) {     /* a new picture starts */
            int k, y, bad = 0;
            in++; t0 = clock(); k = cp_avc_decode(d, b + a, (int)(i - a), &p); t += clock() - t0;
            if (k < 0) { if (!errs++) printf("  first error in picture %d: 0x%x\n", in, cp_avc_error(d)); }
            if (k == 1) {
                const unsigned char *pl[3]; int j; pl[0] = p.y; pl[1] = p.u; pl[2] = p.v; out++;
                for (j = 0; j < 3; j++) for (y = 0; y < (j ? p.h / 2 : p.h); y++) {
                    int w = j ? p.w / 2 : p.w, s = j ? p.cstride : p.ystride;
                    if (fread(line, 1, w, r) != (size_t)w || memcmp(line, pl[j] + (long)y * s, w)) bad = 1;
                }
                if (bad && !wrong++) printf("  first wrong picture: %d\n", out);
            }
            a = i; slice = 0;
        }
        if (st) { if (ty == 1 || ty == 5) slice = 1; i += 2; }
    }
    printf("  %d pictures in, %d out (%dx%d), %d wrong, %d errors, %.1f MB memory, %.2f ms each on this PC\n", in, out, p.w, p.h, wrong, errs, cp_avc_memory(d) / 1048576.0, in ? 1000.0 * t / CLOCKS_PER_SEC / in : 0);
    cp_avc_close(d);
    n = in > 0 && in == out && !wrong && !errs && fread(line, 1, 1, r) == 0;
    printf("RESULT: %s\n", n ? "PASS (same as FFmpeg, every picture)" : "FAIL"); return !n;
}
