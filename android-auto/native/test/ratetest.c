#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../sndrate.h"
int main(void)
{
    static short in[16000], out[100000]; int rates[] = { 16000, 22050, 44100, 48000 }, i, r, bad = 0;
    for (i = 0; i < 16000; i++) in[i] = (short)(20000 * sin(6.283185307 * 440 * i / 16000));
    for (r = 0; r < 4; r++) {
        srate_t s; int k = 0, at = 0, worst = 0; sr_init(&s, 16000, rates[r]); srand(1);
        while (at < 16000) { int n = 1 + rand() % 640; if (n > 16000 - at) n = 16000 - at; k += sr_run(&s, in + at, n, out + k, 256); at += n; }
        for (i = 100; i < k - 100; i++) { double w = 20000 * sin(6.283185307 * 440 * ((double)i * s.step / 65536 - 1) / 16000); int e = abs((int)(out[i] - w)); if (e > worst) worst = e; }
        printf("%s %d Hz: %d samples, worst error %d of 20000\n", abs(k - rates[r]) <= 3 && worst < 120 ? "ok  " : "FAIL", rates[r], k, worst); if (abs(k - rates[r]) > 3 || worst >= 120) bad = 1;
    }
    { srate_t s; short x[2] = { 30000, -30000 }, y[20]; int n, j; sr_init(&s, 16000, 44100); n = sr_run(&s, x, 2, y, 1024); for (j = 0; j < n; j++) if (y[j] == 0 && j > 3) bad = 1; printf("%s loudness 400%%: limited, no wrap\n", y[n - 1] < 0 || y[n - 1] == 32767 ? "ok  " : "FAIL"); }
    return bad;
}
