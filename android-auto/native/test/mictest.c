/* PC: the microphone's rate change: length, loudness and pitch */
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include "../micrate.h"
int main(void)
{
    static const int R[] = { 8000, 11025, 16000, 22050, 44100, 48000 }; int i, bad = 0;
    for (i = 0; i < 6; i++) {
        mrate_t m; static short in[128], out[300]; long n = 0, k, z = 0; double sq = 0; int j, last = 0, ok; mr_init(&m, R[i]);
        for (k = 0; k + 128 <= R[i] * 4L; k += 128) {
            int r; for (j = 0; j < 128; j++) in[j] = (short)(8000 * sin(6.283185307 * 400 * (k + j) / R[i]));
            r = mr_run(&m, in, 128, out, 256); for (j = 0; j < r; j++) { if (last < 0 && out[j] >= 0) z++; last = out[j]; sq += (double)out[j] * out[j]; } n += r;
        }
        sq = sqrt(sq / n); ok = labs(n - 64000) < 300 && labs(z - 1600) < 12 && sq > 5300 && sq < 5750;
        printf("%s %5d Hz: %ld samples in 4 s, %ld waves, loudness %.0f\n", ok ? "ok  " : "FAIL", R[i], n, z, sq); bad += !ok;
    }
    printf("RESULT %s\n", bad ? "FAILED" : "all ok"); return bad;
}
