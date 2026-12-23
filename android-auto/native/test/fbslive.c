/* Feeds a recording to fbscreen.c picture by picture, like aa-hu does with the phone's data; twice, as two sessions.
 *   MMI: fbslive FILE.h264 SECONDS      PC (-DPC, fake screen): fbslive FILE.h264 OUT.rgb  (first session's pictures) */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include "../fbscreen.h"
#include "../aa.h"
#ifdef PC
#include "../lmfb.h"
static FILE *o; static unsigned buf[2][800 * 480];
int lmfb_open(lmfb_t *f, int id, int w, int h, unsigned fl) { memset(f, 0, sizeof *f); f->b[0].px = (void *)buf[0]; f->b[1].px = (void *)buf[1]; f->b[0].stride = f->b[1].stride = w * 4; return 0; }
int lmfb_flip(lmfb_t *f) { if (o) fwrite(buf[f->cur], 4, 800 * 480, o); f->cur ^= 1; return 0; }
void lmfb_close(lmfb_t *f) { }
int lm_show(const int *l, int n) { printf("show layer %d\n", l[0]); return 0; }
#endif
uint64_t aa_mono_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000; }
static void say(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); fflush(stdout); }
int main(int c, char **v)
{
    FILE *f = c >= 3 ? fopen(v[1], "rb") : 0; long n, i, a; unsigned char *b, *q; int pass, pics; uint64_t t0;
    if (!f) return 2;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc(n); q = malloc(n);
    if (!b || !q || fread(b, 1, n, f) != (size_t)n) return 3;
#ifdef PC
    o = fopen(v[2], "wb");
#endif
#ifndef PC
    if (c > 3) fbs_boost(atoi(v[3]));       /* third argument: ms of 100 at higher priority */
#endif
    if (fbs_open(say)) return 1;
    for (pass = 0; pass < 2; pass++) {
        fbs_session(); t0 = aa_mono_us(); pics = 0;
        for (a = 0, i = 4; i <= n; i++) {
            /* cut in front of every NAL unit; an SPS/PPS/SEI goes out on its own, which the phone does too */
            if (i < n - 4 && !(b[i] == 0 && b[i + 1] == 0 && b[i + 2] == 0 && b[i + 3] == 1)) continue;
            if (i >= n - 4) i = n;
            memcpy(q, b + a, i - a); fbs_push(q, (int)(i - a)); a = i; pics++;
            if (fbs_want_key()) say("asks for a full picture");
#ifdef PC
            if (pass && pics > 100) break;
#else
            if (aa_mono_us() - t0 > atof(v[2]) * 1e6 / (pass ? 4 : 1)) break;
#endif
        }
        fbs_hide();
#ifdef PC
        if (o) { fclose(o); o = 0; }
#endif
        say("session %d: %d pieces", pass + 1, pics);
    }
    fbs_close();
    return 0;
}
