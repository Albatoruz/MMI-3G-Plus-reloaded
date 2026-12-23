/* PC: draws every App-Connect page through fbscreen.c with a fake screen: pagetest pages.bin OUT.rgb (32-bit pictures) */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../fbscreen.h"
#include "../lmfb.h"
static FILE *o; static unsigned buf[2][800 * 480];
int lmfb_open(lmfb_t *f, int id, int w, int h, unsigned fl) { memset(f, 0, sizeof *f); f->b[0].px = (void *)buf[0]; f->b[1].px = (void *)buf[1]; f->b[0].stride = f->b[1].stride = w * 4; return 0; }
int lmfb_flip(lmfb_t *f) { fwrite(buf[f->cur], 4, 800 * 480, o); f->cur ^= 1; return 0; }
void lmfb_close(lmfb_t *f) { }
static int last_shown; int lm_show(const int *l, int n) { last_shown = l[0]; return 0; }
uint64_t aa_mono_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000; }
static void say(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
int main(int c, char **v)
{
    int i, e = 0;
    if (c < 3 || !(o = fopen(v[2], "wb")) || fbs_open(say)) return 2;
    fbs_pages(v[1]);
    for (i = 0; i < 6; i++) e |= fbs_page(i);
    if (!fbs_page(6) || !fbs_page(-1)) e = 1;       /* must be refused */
    if (fbs_ready()) e |= 2;
    for (i = 0; i < 50; i++) { fbs_tick(); usleep(100000); }
    if (last_shown == 16 || fbs_rescued()) e |= 4;            /* alive for 5 s: nothing happens */
    fbs_cover(1); usleep(5500000); if (last_shown == 16) e |= 8;       /* camera on: hands off */
    fbs_cover(0); usleep(1200000); if (last_shown != 16 || !fbs_rescued() || fbs_rescued()) e |= 16;   /* stuck: Audi's menu */
    fbs_tick(); fbs_show(); if (last_shown != 90) e |= 32;
    fclose(o); printf("pages drawn, errors %d\n", e);
    return e;
}
