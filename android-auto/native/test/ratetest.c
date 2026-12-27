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
        for (i = 100; i < k - 100; i++) { double w = 20000 * sin(6.283185307 * 440 * ((double)i * s.step / 65536 - SR_DELAY) / 16000); int e = abs((int)(out[i] - w)); if (e > worst) worst = e; }
        printf("%s %d Hz: %d samples, worst error %d of 20000\n", abs(k - rates[r]) <= 3 && worst < 120 ? "ok  " : "FAIL", rates[r], k, worst); if (abs(k - rates[r]) > 3 || worst >= 120) bad = 1;
    }
    { srate_t s; short x[2] = { 30000, -30000 }, y[20]; int n, j; sr_init(&s, 16000, 44100); n = sr_run(&s, x, 2, y, 1024); for (j = 0; j < n; j++) if (y[j] == 0 && j > 3) bad = 1; printf("%s loudness 400%%: limited, no wrap\n", y[n - 1] < 0 || y[n - 1] == 32767 ? "ok  " : "FAIL"); }
    {   /* a 6 kHz tone: its mirror at 16 - 6 = 10 kHz must be at least 40 dB lower (straight lines gave about -15 dB) */
        static short t[16000], o[48000]; srate_t s; int n, j; double re6 = 0, im6 = 0, re10 = 0, im10 = 0, a6, a10;
        for (j = 0; j < 16000; j++) t[j] = (short)(16000 * sin(6.283185307 * 6000 * j / 16000.0));
        sr_init(&s, 16000, 44100); n = sr_run(&s, t, 16000, o, 256);
        for (j = 1000; j < n - 1000; j++) { re6 += o[j] * cos(6.283185307 * 6000 * j / 44100.0); im6 += o[j] * sin(6.283185307 * 6000 * j / 44100.0);
            re10 += o[j] * cos(6.283185307 * 10000 * j / 44100.0); im10 += o[j] * sin(6.283185307 * 10000 * j / 44100.0); }
        a6 = sqrt(re6 * re6 + im6 * im6); a10 = sqrt(re10 * re10 + im10 * im10);
        printf("%s mirror tone of 6 kHz at 10 kHz: %.1f dB\n", 20 * log10(a10 / a6) < -40 ? "ok  " : "FAIL", 20 * log10(a10 / a6)); if (20 * log10(a10 / a6) >= -40) bad = 1; }
    return bad;
}
