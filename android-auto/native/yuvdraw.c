/* YUV 4:2:0 -> 0xffRRGGBB (BT.601), only macroblocks that changed. */
#include <stddef.h>
#include "yuvdraw.h"
/* The MMI's graphics memory takes about 1 us per single write, whatever its size. dst is therefore a cacheable mapping:
 * a 32-byte line is allocated in the cache without reading (movca.l), filled, then pushed out as one burst (ocbp). */
#ifdef __SH4__
#define FIRST(d, val) do { register unsigned r0_ __asm__("r0") = (val); __asm__ __volatile__("movca.l %0,@%1" : : "z"(r0_), "r"(d) : "memory"); } while (0)
#define PUSH(d) __asm__ __volatile__("ocbp @%0" : : "r"(d) : "memory")
#define PREF(p) __asm__ __volatile__("pref @%0" : : "r"(p))
#else
#define FIRST(d, val) (*(d) = (val))
#define PUSH(d) ((void)0)
#define PREF(p) ((void)0)
#endif
static int ty[256], rv[256], gu[256], gv[256], bu[256];
static unsigned char clip[1024];
#define C (clip + 384)
void yuv_init(int full)
{
    int i;
    for (i = 0; i < 256; i++) {
        ty[i] = full ? i << 16 : 76309 * (i - 16);
        rv[i] = (full ? 91881 : 104597) * (i - 128) + 32768;
        gu[i] = (full ? -22554 : -25675) * (i - 128);
        gv[i] = (full ? -46802 : -53279) * (i - 128) + 32768;
        bu[i] = (full ? 116130 : 132201) * (i - 128) + 32768;
    }
    for (i = -384; i < 640; i++) C[i] = i < 0 ? 0 : i > 255 ? 255 : i;
}
int yuv_lines;
void px_row(unsigned *d, const unsigned *s, int n)
{
    int i;
    for (; n > 0; n -= 8, d += 8, s += 8) { FIRST(d, s[0]); for (i = 1; i < 8; i++) d[i] = s[i]; PUSH(d); }
}
void yuv_blank(unsigned *have, unsigned char *shadow, int mbs, unsigned char *dst, unsigned stride)
{
    static const unsigned char black[2] = { 16, 128 };
    int i, x, y;
    for (i = 0; i < mbs; i++) have[i] = 0;
    for (i = 0; i < mbs * 384; i++) shadow[i] = black[i >= mbs * 256];
    for (y = 0; y < mbs * 256 / (int)(stride / 4); y++) for (x = 0; x < (int)(stride / 4); x += 8) {
        unsigned *d = (unsigned *)(dst + y * stride) + x;
        unsigned v = 0xff000000u | C[ty[16] >> 16] * 0x10101u;
        FIRST(d, v); for (i = 1; i < 8; i++) d[i] = v;
        PUSH(d);
    }
}
int yuv_draw(const unsigned char *pic, int mbw, int mbh, const unsigned *now, unsigned *have, unsigned char *shadow,
             unsigned char *dst, unsigned stride)
{
    int w = mbw * 16, x, y, k, j, n = 0;
    const unsigned char *up = pic + w * mbh * 16, *vp = up + w * mbh * 4;
    ptrdiff_t sh = shadow - pic;                     /* the same place in the copy of what dst shows */
    for (y = 0; y < mbh; y++) for (x = 0; x < mbw; x++, now++, have++) {
        const unsigned char *l, *u, *v;
        if (*now == *have) continue;
        *have = *now; n++;
        l = pic + y * 16 * w + x * 16; u = up + y * 8 * (w / 2) + x * 8; v = vp + y * 8 * (w / 2) + x * 8;
        for (j = 0; j < 8; j++, l += 2 * w, u += w / 2, v += w / 2) {
          PREF(l + 2 * w); PREF(l + 2 * w + sh); PREF(l + 3 * w); PREF(l + 3 * w + sh);
          PREF(u + w / 2); PREF(u + w / 2 + sh); PREF(v + w / 2); PREF(v + w / 2 + sh);
          for (k = 0; k < 2; k++) {      /* 8x2 pixels, 2 lines of 32 bytes */
            const unsigned *a = (const unsigned *)(l + k * 8), *b = (const unsigned *)(l + w + k * 8);
            const unsigned *c = (const unsigned *)(u + k * 4), *e = (const unsigned *)(v + k * 4);
            unsigned *a0 = (unsigned *)((unsigned char *)a + sh), *b0 = (unsigned *)((unsigned char *)b + sh);
            unsigned *c0 = (unsigned *)((unsigned char *)c + sh), *e0 = (unsigned *)((unsigned char *)e + sh);
            unsigned *d, chroma = (*c ^ *c0) | (*e ^ *e0);
            int q, i;
            if (chroma) { *c0 = *c; *e0 = *e; }
            for (q = 0; q < 2; q++, a = b, a0 = b0) {
                const unsigned char *p = (const unsigned char *)a, *cu = (const unsigned char *)c, *cv = (const unsigned char *)e;
                if (!(chroma | (a[0] ^ a0[0]) | (a[1] ^ a0[1]))) continue;
                a0[0] = a[0]; a0[1] = a[1]; yuv_lines++;
                d = (unsigned *)(dst + (y * 16 + j * 2 + q) * stride) + x * 16 + k * 8;
                for (i = 0; i < 4; i++) {
                    int r = rv[cv[i]], g = gu[cu[i]] + gv[cv[i]], bb = bu[cu[i]], t = ty[p[2 * i]];
#define RGB(t) (0xff000000u | C[((t) + r) >> 16] << 16 | C[((t) + g) >> 16] << 8 | C[((t) + bb) >> 16])
                    if (!i) FIRST(d, RGB(t)); else d[2 * i] = RGB(t);
                    t = ty[p[2 * i + 1]];
                    d[2 * i + 1] = RGB(t);
                }
                PUSH(d);
            }
          }
        }
    }
    return n;
}
