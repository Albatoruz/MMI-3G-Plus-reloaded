/* One result picture of an SD card on our own layer: aa-show FILE.aapic SECONDS
 * FILE: "AAP2", 256 colours (0xAARRGGBB), then pairs: count, colour. 800x480. Written by tester/make_card.py.
 * Leaves the reversing camera alone, and always gives the screen back to Audi's menu. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "camwatch.h"
#include "lmfb.h"
#include "lmshow.h"
#include "yuvdraw.h"
#define LAYER 91            /* 90 is Android Auto, which may be running */
static volatile sig_atomic_t stop;
static void on_signal(int s) { (void)s; stop = 1; }
static int put(int id) { return lm_show(&id, 1); }
int main(int c, char **v)
{
    static unsigned pal[256], row[800]; static cam_t cam; lmfb_t fb; FILE *f; char m[4]; int x = 0, y = 0, n, p, i, secs, shown = 0;
    if (c != 3 || !(f = fopen(v[1], "rb")) || fread(m, 1, 4, f) != 4 || memcmp(m, "AAP2", 4) || fread(pal, 4, 256, f) != 256) { printf("aa-show: no picture\n"); return 2; }
    secs = atoi(v[2]); if (secs < 1 || secs > 60) secs = 12;
    signal(SIGTERM, on_signal); signal(SIGINT, on_signal); signal(SIGHUP, on_signal);
    if (cam_open() || cam_poll(&cam, 0, 0) || cam.up) { printf("aa-show: reversing camera is on, or cannot tell\n"); return 3; }
    if (lmfb_open(&fb, LAYER, 800, 480, LMFB_ARGB8888 | LMFB_CPU_FAST)) { printf("aa-show: %s (%d)\n", fb.step, fb.err); lmfb_close(&fb); return 4; }
    while (y < 480 && (n = getc(f)) != EOF && (p = getc(f)) != EOF)
        while (n-- > 0 && y < 480) { row[x++] = pal[p]; if (x == 800) { px_row((unsigned *)(fb.b[fb.cur].px + y * fb.b[fb.cur].stride), row, 800); x = 0; y++; } }
    if (y == 480 && !lmfb_flip(&fb) && !put(LAYER)) shown = 1;
    for (i = 0; shown && i < secs * 5 && !stop; i++) { usleep(200000); if (cam_poll(&cam, i * 200L, 0) || cam.up) break; }
    if (shown && !cam.up) put(LM_HMI);
    lmfb_close(&fb);
    return shown ? 0 : 5;
}
