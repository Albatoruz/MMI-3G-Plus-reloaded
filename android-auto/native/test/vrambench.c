/* How fast can we get pixels into the layer's back buffer? Shows nothing. vrambench [flags] */
#include <dlfcn.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../lmfb.h"
#define W 800
#define H 120                    /* a quarter of the screen */
static lmfb_t fb;
static void on_sig(int s) { signal(s, SIG_DFL); printf("signal %d\n", s); fflush(stdout); lmfb_close(&fb); _exit(9); }
static double ms(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
static double t0;
static void go(void) { t0 = ms(); }
static void out(const char *n) { double t = ms() - t0; printf("%-34s %7.1f ms, full screen %7.1f ms\n", n, t, t * 4); fflush(stdout); }
int main(int c, char **v)
{
    unsigned flags = c > 1 ? strtoul(v[1], 0, 0) : 0x84, *src; unsigned char *d; int x, y, i, e; unsigned st;
    void *ctx = 0, *s2 = 0; unsigned in[64];
    int (*ctx_create)(void **), (*ctx_set)(void *, void *), (*begin)(void *), (*endd)(void *), (*finish)(void *);
    int (*blit2)(void *, void *, void *, int, int, int, int, int, int);
    int (*image)(void *, const void *, int, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned);
    int (*create)(void **, void *, int, int, int, void *, unsigned), (*info)(void *, void *), (*sfree)(void *), (*ctx_free)(void *);
    signal(SIGSEGV, on_sig); signal(SIGBUS, on_sig); signal(SIGILL, on_sig); signal(SIGALRM, on_sig); signal(SIGTERM, on_sig); alarm(20);
    src = memalign(32, W * H * 4); memset(src, 0x55, W * H * 4);
    e = lmfb_open(&fb, 90, W, 480, flags);
    printf("flags %#x: %s %d, buffer flags %#x\n", flags, e ? fb.step : "ok", fb.err, fb.b[0].flags);
    if (e) { lmfb_close(&fb); return 1; }
    d = fb.b[fb.cur].px; st = fb.b[fb.cur].stride;
    go(); for (y = 0; y < H; y++) { volatile unsigned *p = (unsigned *)(d + y * st); for (x = 0; x < W; x++) p[x] = 0xff000000; } out("32-bit writes");
    go(); for (y = 0; y < H; y++) { volatile unsigned short *p = (unsigned short *)(d + y * st); for (x = 0; x < W; x++) p[x] = 0; } out("16-bit writes, half the data");
    go(); for (y = 0; y < H; y++) { volatile double *p = (double *)(d + y * st); for (x = 0; x < W / 2; x++) p[x] = 0.0; } out("64-bit writes");
    go(); for (y = 0; y < H; y++) memcpy(d + y * st, src + y * W, W * 4); out("memcpy");
    go(); for (i = 0; i < 4; i++) memset(src, i, W * H * 4); printf("(normal memory, same data: %.1f ms)\n", (ms() - t0) / 4);
#define F(p, n) if (!(*(void **)&p = dlsym(fb.lib, n))) { printf("no %s\n", n); goto end; }
    F(ctx_create, "gf_context_create") F(ctx_set, "gf_context_set_surface") F(ctx_free, "gf_context_free")
    F(begin, "gf_draw_begin") F(endd, "gf_draw_end") F(finish, "gf_draw_finish") F(blit2, "gf_draw_blit2")
    F(image, "gf_draw_image") F(create, "gf_surface_create") F(info, "gf_surface_get_info") F(sfree, "gf_surface_free")
    e = ctx_create(&ctx); if (e) { printf("context %d\n", e); goto end; }
    e = ctx_set(ctx, fb.b[fb.cur].surf); if (e) { printf("set surface %d\n", e); goto end; }
    e = begin(ctx); if (e) { printf("begin %d\n", e); goto end; }
    go(); e = image(ctx, src, fb.b[fb.cur].format, W * 4, 0, 0, W, H, 0); printf("draw_image: %d\n", e); finish(ctx); out("chip draws from normal memory");
    endd(ctx);
    for (i = 1; i <= 3; i++) {
        s2 = 0; e = create(&s2, fb.dev, W, H, fb.b[fb.cur].format, 0, i);
        if (e) { printf("own surface %d: error %d\n", i, e); continue; }
        memset(in, 0, sizeof in); info(s2, in); printf("own surface %d: line %u, address %#x, flags %#x\n", i, in[4], in[5], in[10]);
        if (in[5]) { go(); for (y = 0; y < H; y++) memcpy((char *)in[5] + y * in[4], src + y * W, W * 4); out("  memcpy into it"); }
        if (begin(ctx) == 0) { go(); e = blit2(ctx, s2, fb.b[fb.cur].surf, 0, 0, W - 1, H - 1, 0, 0); finish(ctx); printf("  blit: %d\n", e); out("  chip copies it to the layer"); endd(ctx); }
        sfree(s2);
    }
end:
    if (ctx) ctx_free(ctx);
    lmfb_close(&fb); puts("closed"); return 0;
}
