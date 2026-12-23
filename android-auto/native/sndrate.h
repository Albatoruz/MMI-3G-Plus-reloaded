/* 16 kHz mono S16 -> any higher rate, straight lines between the samples, with the volume. Fixed point: the SH4 has plenty to do. */
#ifndef SNDRATE_H
#define SNDRATE_H
typedef struct { unsigned pos, step; int a, b, have; } srate_t;       /* pos: 16.16 between a and b */
static void sr_init(srate_t *s, int from, int to) { s->pos = 0; s->step = (unsigned)(((unsigned long long)from << 16) / to); s->a = s->b = 0; s->have = 0; }
/* n samples in, returns the number written; out needs n * to / from + 2 */
static int sr_run(srate_t *s, const short *in, int n, short *out, int gain256)
{
    int k = 0, i;
    for (i = 0; i < n; i++) {
        s->a = s->b; s->b = in[i];
        while (s->pos < 65536) {
            int v = s->a + (int)(((long long)(s->b - s->a) * s->pos) >> 16);
            v = v * gain256 / 256; out[k++] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); s->pos += s->step;
        }
        s->pos -= 65536;
    }
    return k;
}
#endif
