/* Android Auto picture drawn by our own program (no media player), docs/APP-CONNECT.md section 8.
 *   fbplay --info               registers our layer, prints the buffer layout, shows and draws nothing
 *   fbplay --chart SECONDS      sharpness chart, 800x480
 *   fbplay FILE.h264 SECONDS    decodes and shows a recording at its real speed (30 frames/s), prints the timing
 * A last argument "copy" lets the graphics chip copy the shown picture into the next buffer (flag 8), so each
 * changed block is drawn once instead of twice.
 * Audi's menu comes back at the end, on Ctrl-C, on a crash and after SECONDS + 5 at the latest.
 * PC build (-DPC): fbplay FILE.h264 OUT.rgb   writes what the screen would hold (two buffers, as on the MMI). */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../swdec/h264bsd_decoder.h"
#include "../swdec/fast.h"
#include "../yuvdraw.h"
#define W 800
#define H 480
#define LAYER 90
static double cpu(void) { return clock() * 1000.0 / CLOCKS_PER_SEC; }
#ifndef PC
#include <pthread.h>
#include "../lmfb.h"
#include "../lmshow.h"
static lmfb_t fb; static int shown;
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
static void wait_ms(double ms) { if (ms > 0) usleep((unsigned)(ms * 1000)); }
static int flip_wait(void);
static void end(void) { int m = 16; flip_wait(); if (shown) lm_show(&m, 1); shown = 0; lmfb_close(&fb); }
static void on_sig(int s) { int m = 16; signal(s, SIG_DFL); if (shown) lm_show(&m, 1); lmfb_close(&fb); _exit(9); }
/* Showing a buffer waits for the screen (about 7 ms): done in a second thread while the next picture is decoded. */
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int job, flip_err;
static void *flipper(void *a)
{
    for (;;) {
        int e;
        pthread_mutex_lock(&mx); while (!job) pthread_cond_wait(&cv, &mx); pthread_mutex_unlock(&mx);
        e = lmfb_flip(&fb);
        pthread_mutex_lock(&mx); job = 0; flip_err |= e; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mx);
    }
    return a;
}
static int flip_wait(void) { int e; pthread_mutex_lock(&mx); while (job) pthread_cond_wait(&cv, &mx); e = flip_err; pthread_mutex_unlock(&mx); return e; }
static void flip_start(void) { pthread_mutex_lock(&mx); job = 1; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mx); }
static int show(void) { int m = LAYER; if (lm_show(&m, 1) < 0) { perror("show"); return -1; } shown = 1; return 0; }
static unsigned char *px(void) { return fb.b[fb.cur].px; }
static unsigned stride(void) { return fb.b[fb.cur].stride; }
#endif

static u32 have[2][(W / 16) * (H / 16)]; static unsigned shadow[2][W * H * 3 / 8]; static int blank[2];

#ifndef PC
static void chart(unsigned char *p, unsigned st)
{
    int x, y;
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        unsigned c = 0xff202020;
        if (x < 2 || y < 2 || x >= W - 2 || y >= H - 2) c = 0xffff0000;                  /* red frame: 2 px */
        else if (x == 10 || y == 10 || x == W - 11 || y == H - 11) c = 0xffffff00;        /* yellow: 10 px in */
        else if (y >= 40 && y < 200 && x >= 40 && x < 760) {                              /* line patterns */
            int f = (x - 40) / 180, w = f == 0 || f == 2 ? 1 : 2, k = f < 2 ? x : y;
            c = (k / w) & 1 ? 0xffffffff : 0xff000000;
            if ((x - 40) % 180 > 160) c = 0xff202020;
        } else if (y >= 230 && y < 290 && x >= 40 && x < 760) {                           /* colours */
            static const unsigned col[6] = { 0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff, 0xff808080, 0xff000000 };
            c = col[(x - 40) / 120];
        } else if (y >= 320 && y < 440 && x >= 40 && x < 760) {                           /* grey ramp */
            unsigned g = (x - 40) * 255 / 719; c = 0xff000000 | g << 16 | g << 8 | g;
        }
        ((unsigned *)(p + y * st))[x] = c;
        if ((x & 7) == 7) __asm__ __volatile__("ocbp @%0" : : "r"((unsigned *)(p + y * st) + x - 7) : "memory");
    }
}
#endif

int main(int c, char **v)
{
    FILE *f; long n, left; u8 *b, *p, *pic; storage_t *s; u32 used, id, idr, err, w = 0, h = 0;
    int r, cur = 0, ready = 0; double dec = 0, draw = 0, t0, t, wd = 0, ww = 0; long frames = 0, late = 0, mbs = 0; int dropped = 0;
#ifdef PC
    FILE *o; static unsigned buf[2][W * H];
    if (c != 3) return 2;
#else
    double start = 0, limit, wdec = 0, wdraw = 0, wflip = 0, w0; int e, copy = c > 3 && !strcmp(v[3], "copy");
    if (c < 2) { puts("usage: fbplay --info | --chart SECONDS | FILE SECONDS"); return 2; }
    limit = c > 2 ? atof(v[2]) : 10;
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGHUP, on_sig); signal(SIGSEGV, on_sig); signal(SIGBUS, on_sig);
    signal(SIGALRM, on_sig); signal(SIGPIPE, SIG_IGN); alarm(60);
    setvbuf(stdout, NULL, _IOLBF, 0);
#endif
    if (strncmp(v[1], "--", 2)) {
        if (!(f = fopen(v[1], "rb"))) { perror(v[1]); return 2; }
        fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
        if (!(b = malloc(n)) || fread(b, 1, n, f) != (size_t)n) { puts("cannot load the recording"); return 3; }
        fclose(f);
    } else { b = 0; n = 0; }
#ifndef PC
    alarm((unsigned)limit + 5);         /* again: loading from the card takes seconds */
    e = lmfb_open(&fb, LAYER, W, H, LMFB_ARGB8888 | LMFB_CPU_FAST | (copy ? 8 : 0));
    printf("layer %d: %s (%d); buffer %d: number %u, format %#x, line %u bytes, address %p, flags %#x\n", LAYER,
           e ? fb.step : "ok", fb.err, fb.cur, fb.b[0].sid, fb.b[0].format, fb.b[0].stride, (void *)fb.b[0].px, fb.b[0].flags);
    if (e) { end(); return 1; }
    if (!strcmp(v[1], "--info")) { end(); puts("closed"); return 0; }
    if (!strcmp(v[1], "--chart")) {
        t = now_ms(); chart(px(), stride()); printf("one full picture drawn in %.1f ms\n", now_ms() - t);
        if (lmfb_flip(&fb) || show()) { printf("%s (%d)\n", fb.step ? fb.step : "show", fb.err); end(); return 1; }
        chart(px(), stride()); wait_ms(limit * 1000); end(); puts("closed"); return 0;
    }
#else
    if (!(o = fopen(v[2], "wb"))) return 2;
#endif
#ifndef PC
    { pthread_t th; if (pthread_create(&th, NULL, flipper, NULL)) { puts("thread"); end(); return 1; } }
#endif
    s = h264bsdAlloc(); if (!s || h264bsdInit(s, 1)) return 4;
    p = b; left = n;
    while (left > 0) {
#ifndef PC
        w0 = now_ms();
#endif
        t0 = cpu(); r = h264bsdDecode(s, p, left, 0, &used); t = cpu() - t0;
#ifndef PC
        wdec += now_ms() - w0;
#endif
        dec += t; wd = wd > t ? wd : t;
        p += used; left -= used;
        if (r == H264BSD_HDRS_RDY) {
            w = h264bsdPicWidth(s); h = h264bsdPicHeight(s); yuv_init(h264bsdVideoRange(s));
            printf("%lux%lu\n", (unsigned long)w * 16, (unsigned long)h * 16);
            if (w * 16 != W || h * 16 != H) { puts("only 800x480 here"); break; }
        } else if (r == H264BSD_PIC_RDY) {
            while ((pic = h264bsdNextOutputPicture(s, &id, &idr, &err))) {
                const u32 *now = fast_map(pic, w * h);
                frames++;
#ifndef PC
                if (!start) start = now_ms();
                t = start + frames * 1000.0 / 30 - now_ms();            /* > 0 = early */
                if (t < -100) late++;                                  /* behind: all pictures are shown, just later */
                w0 = now_ms(); r = flip_wait(); wflip += now_ms() - w0;
                if (r) { printf("%s (%d)\n", fb.step, fb.err); end(); return 1; }
                w0 = now_ms(); t0 = cpu(); {
                    int k = copy ? 0 : fb.cur;
                    if (!blank[k]) { blank[k] = 1; yuv_blank(have[k], (u8 *)shadow[k], w * h, px(), stride()); }
                    mbs += yuv_draw(pic, w, h, now, have[k], (u8 *)shadow[k], px(), stride());
                } t0 = cpu() - t0; wdraw += now_ms() - w0;
                draw += t0; ww = ww > t0 ? ww : t0;
                wait_ms(start + frames * 1000.0 / 30 - now_ms());
                flip_start(); r = H264BSD_PIC_RDY;
                if (!ready) { ready = 1; flip_wait(); if (show()) { end(); return 1; } }
#else
                t0 = cpu(); {
                    if (!blank[cur]) { blank[cur] = 1; yuv_blank(have[cur], (u8 *)shadow[cur], w * h, (u8 *)buf[cur], W * 4); }
                    mbs += yuv_draw(pic, w, h, now, have[cur], (u8 *)shadow[cur], (u8 *)buf[cur], W * 4);
                } draw += cpu() - t0;
                fwrite(buf[cur], 4, W * H, o); cur ^= 1; ready = 1;
#endif
            }
        } else if (r >= H264BSD_ERROR && !used) break;
#ifndef PC
        if (start && now_ms() - start > limit * 1000) break;
#endif
    }
#ifndef PC
    if (start) printf("%.1f s, by the clock: decode %.0f, draw %.0f, flip %.0f ms in all\n", (now_ms() - start) / 1000, wdec, wdraw, wflip);
    end();
#endif
    if (!frames) { puts("no pictures"); return 1; }
    printf("%ld pictures: decode %.2f ms (worst %.0f), draw %.2f ms (worst %.0f), %.0f blocks, %.0f lines each; behind %ld, not shown %d\n",
           frames, dec / frames, wd, draw / frames, ww, (double)mbs / frames, (double)yuv_lines / frames, late, dropped);
    (void)cur; (void)ready;
    return 0;
}
