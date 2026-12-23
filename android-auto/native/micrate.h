/* any rate -> 16 kHz mono S16, with loudness. Every new sample is the mean of the old signal over its own length (a simple low-pass when going down). */
#ifndef MICRATE_H
#define MICRATE_H
typedef struct { int from; long long acc; int fill; } mrate_t;       /* one old sample is 16000 units long, one new sample "from" units */
static void mr_init(mrate_t *m, int from) { m->from = from; m->acc = 0; m->fill = 0; }
static int mr_run(mrate_t *m, const short *in, int n, short *out, int gain256)
{
    int i, k = 0;
    for (i = 0; i < n; i++) {
        int left = 16000;
        while (left > 0) {
            int t = m->from - m->fill; if (t > left) t = left;
            m->acc += (long long)in[i] * t; m->fill += t; left -= t;
            if (m->fill == m->from) { int v = (int)(m->acc / m->from) * gain256 / 256; out[k++] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); m->acc = 0; m->fill = 0; }
        }
    }
    return k;
}
#endif
