/* 16 kHz mono S16 -> any higher rate, with the volume. Each output sample is a weighted sum of the 16 nearest input samples
 * (a windowed sinc low-pass, 256 phases): straight lines between samples left harsh mirror tones above 8 kHz ("low quality",
 * user 2026-12-25). Fixed-point weights; the SH4 does about 0.7 million multiply-adds a second for it. */
#ifndef SNDRATE_H
#define SNDRATE_H
#include <math.h>
#define SR_TAPS 16
#define SR_PHASES 256
#define SR_DELAY (SR_TAPS / 2)          /* input samples between going in and coming out */
typedef struct { unsigned pos, step; short w[SR_TAPS]; int have; } srate_t;     /* pos: 16.16 between the two middle samples */
static short sr_h[SR_PHASES + 1][SR_TAPS];      /* Q14 weights, each phase sums to 1.0 */
static int sr_ready;
static void sr_table(void)
{
    int p, j; const double c = 0.85, pi = 3.14159265358979, half = SR_TAPS / 2;    /* pass up to 0.85 x 8 kHz (6.8 kHz: all of speech) */
    for (p = 0; p <= SR_PHASES; p++) {
        double f = (double)p / SR_PHASES, h[SR_TAPS], s = 0;
        for (j = 0; j < SR_TAPS; j++) {
            double t = (j - (half - 1)) - f, x = c * t, w = fabs(t) >= half ? 0 : 0.42 + 0.5 * cos(pi * t / half) + 0.08 * cos(2 * pi * t / half);   /* Blackman */
            h[j] = (fabs(x) < 1e-9 ? 1 : sin(pi * x) / (pi * x)) * w; s += h[j];
        }
        for (j = 0; j < SR_TAPS; j++) sr_h[p][j] = (short)floor(h[j] / s * 16384 + 0.5);
    }
    sr_ready = 1;
}
static void sr_init(srate_t *s, int from, int to)
{
    if (!sr_ready) sr_table();
    s->pos = 0; s->step = (unsigned)(((unsigned long long)from << 16) / to); s->have = 0;
    { int j; for (j = 0; j < SR_TAPS; j++) s->w[j] = 0; }
}
/* n samples in, returns the number written; out needs n * to / from + 2 */
static int sr_run(srate_t *s, const short *in, int n, short *out, int gain256)
{
    int k = 0, i, j;
    for (i = 0; i < n; i++) {
        for (j = 0; j < SR_TAPS - 1; j++) s->w[j] = s->w[j + 1];
        s->w[SR_TAPS - 1] = in[i];
        while (s->pos < 65536) {
            const short *h = sr_h[s->pos >> 8]; int a = 0, v;          /* fits in 32 bits: the weights add up to about 1.3 */
            for (j = 0; j < SR_TAPS; j++) a += s->w[j] * h[j];
            v = (int)(a >> 14);
            v = v * gain256 / 256; out[k++] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); s->pos += s->step;
        }
        s->pos -= 65536;
    }
    return k;
}
#endif
