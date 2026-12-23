/* Burst writes to the layer's back buffer: second, cacheable mapping of the same memory; every 32-byte line is
 * allocated without reading (movca.l), filled and pushed out + dropped at once (ocbp). Shows nothing. */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "../lmfb.h"
#define W 800
static lmfb_t fb;
static void on_sig(int s) { signal(s, SIG_DFL); printf("signal %d\n", s); fflush(stdout); lmfb_close(&fb); _exit(9); }
static double ms(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
static void burst(unsigned *d, const unsigned *s, int lines)
{
    for (; lines--; d += 8, s += 8) {
        register unsigned r0 __asm__("r0") = s[0];
        __asm__ __volatile__("movca.l %0,@%1" : : "z"(r0), "r"(d) : "memory");
        d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d[4] = s[4]; d[5] = s[5]; d[6] = s[6]; d[7] = s[7];
        __asm__ __volatile__("ocbp @%0" : : "r"(d) : "memory");
    }
}
int main(void)
{
    unsigned *src, st, bad = 0; unsigned char *d, *m; off64_t pa = 0; size_t len, got = 0; int i, h, y, e; double t;
    signal(SIGSEGV, on_sig); signal(SIGBUS, on_sig); signal(SIGILL, on_sig); signal(SIGALRM, on_sig); signal(SIGTERM, on_sig); alarm(15);
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (lmfb_open(&fb, 90, W, 480, 0x84)) { printf("%s %d\n", fb.step, fb.err); lmfb_close(&fb); return 1; }
    d = fb.b[fb.cur].px; st = fb.b[fb.cur].stride; len = st * 480;
    e = mem_offset64(d, NOFD, len, &pa, &got);
    printf("virtual %p, physical %#llx, contiguous %u of %u, error %d\n", (void *)d, (unsigned long long)pa, (unsigned)got, (unsigned)len, e ? errno : 0);
    if (e || got < len || ((unsigned)pa & 31)) { puts("not usable"); lmfb_close(&fb); return 1; }
    h = (unsigned)pa & 4095;
    m = mmap64(0, len + h, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_PHYS, NOFD, pa - h);
    if (m == MAP_FAILED) { printf("map: %s\n", strerror(errno)); lmfb_close(&fb); return 1; }
    src = memalign(32, W * 480 * 4); for (i = 0; i < W * 480; i++) src[i] = i * 2654435761u;
    for (i = 0; i < 3; i++) {
        static const int hh[3] = { 1, 48, 480 };
        for (y = 0; y < W * 480; y++) src[y] += 0x01010101;
        t = ms(); for (y = 0; y < hh[i]; y++) burst((unsigned *)(m + h + y * st), src + y * W, W / 8);
        t = ms() - t; for (bad = 0, y = 0; y < hh[i]; y += hh[i] > 48 ? 16 : 1) bad += memcmp(d + y * st, src + y * W, W * 4) != 0;
        printf("%d lines in bursts: %.2f ms, wrong lines when read back: %u\n", hh[i], t, bad);
        if (bad) break;
    }
    munmap(m, len + h); lmfb_close(&fb); puts("closed"); return 0;
}
