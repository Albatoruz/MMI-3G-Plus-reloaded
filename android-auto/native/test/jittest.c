/* PC: the reserve of aa-sound with a pretend clock and output: every sample once and in order, no pause when pieces are up to 0.2 s late */
#include <stdio.h>
#include <string.h>
#include "../sndjit.h"
static int bad;
static void run(const char *w, int late_every, double late, int max_gaps, double max_len)
{
    static jit_t j; static short b[640]; double t = 0, played = 0, arrive = 0, behind = 0; int sent = 0, got = 0, i, r, wrong = 0, dry = 0; const int N = 32000;
    jit_init(&j, 0);
    for (;;) {
        while (sent < N && arrive <= t && jit_room(&j) >= 2048) {
            for (i = 0; i < 1024; i++) { short v = (short)(sent + i); memcpy(j.q + j.n, &v, 2); j.n += 2; }
            sent += 1024; if (sent > N) sent = N; behind = late_every && (sent / 1024) % late_every == 0 ? late : 0; arrive = sent / 16000.0 + behind;
        }
        r = jit_take(&j, b, sent >= N, t); if (r == -2) break;
        if (r > 0) { for (i = 0; i < r; i++) wrong += b[i] != (short)(got + i); got += r; }
        if (played < t && got && got < N) { dry++; played = t; }
        if (r >= 0) played = (played > t ? played : t) + (r ? r : 128) / 16000.0;
        t = r > 0 && played - t > 0.116 ? played - 0.116 : t + 0.008;
        if (t > 30) { wrong = 999; break; }
    }
    i = !wrong && got >= N && j.gaps <= max_gaps && !dry && played < max_len; bad += !i;
    printf("%s %s: %d samples, %d wrong, %d pauses, output dry %d times, 2 s took %.2f s\n", i ? "ok  " : "FAIL", w, got, wrong, j.gaps, dry, played);
}
int main(void)
{
    run("on time", 0, 0, 0, 2.6); run("every 5th piece 0.1 s late", 5, .1, 0, 2.6); run("every 7th 0.2 s late", 7, .2, 0, 2.7); run("a gap of 0.6 s: one pause", 20, .6, 1, 3.3);
    printf("RESULT %s\n", bad ? "FAILED" : "all ok"); return bad;
}
