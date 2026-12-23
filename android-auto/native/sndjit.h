/* The reserve in front of the car's sound output: 0.35 s is collected before a piece starts, so that pictures or the cable may be late now and then.
 * Empty in the middle of a piece: collect again, one short pause instead of many chopped words. Used by aa-sound; test/jittest.c. */
#define JIT_SIZE 64000
#define JIT_RESERVE 11200                /* bytes: 0.35 s of 16 kHz mono */
typedef struct { unsigned char q[JIT_SIZE]; int n, hold, started, gaps; double since, last; } jit_t;
static void jit_init(jit_t *j, double now) { j->n = j->started = j->gaps = 0; j->hold = 1; j->since = j->last = now; }
static int jit_room(const jit_t *j) { return JIT_SIZE - j->n; }
/* samples to play now (at most 640); 0 = play a little silence; -1 = wait, the output still has some; -2 = the end */
static int jit_take(jit_t *j, short *out, int eof, double now)
{
    int k;
    if (j->hold && (eof || j->n >= JIT_RESERVE || (j->n > 1 && now - j->since > 0.6))) j->hold = 0;
    if (j->hold) return 0;
    if (j->n > 1) {
        k = j->n / 2 > 640 ? 640 : j->n / 2;
        memcpy(out, j->q, k * 2); j->n -= k * 2; memmove(j->q, j->q + k * 2, j->n); j->last = now; j->started = 1; return k;
    }
    if (eof) return -2;
    if (now - j->last < 0.08) return -1;                /* the output holds 0.116 s */
    j->hold = 1; j->since = now; j->gaps++; return 0;
}
