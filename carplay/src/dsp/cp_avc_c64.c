/* The heaviest steps of H.264 decoding for the TI C64x, 4 to 8 pixels at a time. Own code, from the public H.264
 * standard (8.4.2.2 sample interpolation, 8.4.2.3 weighting) and TI's list of compiler intrinsics.
 * Little endian. Checked against FFmpeg in dsp/sim. On the PC this file is empty: plain libavc runs there. */
#ifdef _TMS320C6X
#include "ih264_typedefs.h"
#include "cp_avc_c64.h"
typedef unsigned char u8; typedef unsigned int u32;
#define L4(p) _mem4_const(p)
#define S4(p) _mem4(p)
#define L8(p) _mem8_const(p)
#define S8(p) _mem8(p)
#define REP4(v) (_pack2((v) & 255, (v) & 255) | _pack2((v) & 255, (v) & 255) << 8)

/* a block, 4, 8 or 16 bytes wide */
static void copy(const u8 *restrict s, int ss, u8 *restrict d, int ds, int w, int h)
{
    int i;
    if (w == 4) for (i = 0; i < h; i++) { S4(d) = L4(s); s += ss; d += ds; }
    else if (w == 8) for (i = 0; i < h; i++) { S8(d) = L8(s); s += ss; d += ds; }
    else for (i = 0; i < h; i++) { long long a = L8(s), b = L8(s + 8); S8(d) = a; S8(d + 8) = b; s += ss; d += ds; }
}
/* the rounded mean of two blocks */
static void mean(const u8 *restrict a, int as, const u8 *restrict b, int bs, u8 *restrict d, int ds, int w, int h)
{
    int i;
    if (w == 4) for (i = 0; i < h; i++) { S4(d) = _avgu4(L4(a), L4(b)); a += as; b += bs; d += ds; }
    else if (w == 8) for (i = 0; i < h; i++) { long long x = L8(a), y = L8(b); S8(d) = _itoll(_avgu4(_hill(x), _hill(y)), _avgu4(_loll(x), _loll(y))); a += as; b += bs; d += ds; }
    else for (i = 0; i < h; i++) {
        long long x = L8(a), y = L8(b), p = L8(a + 8), q = L8(b + 8);
        S8(d) = _itoll(_avgu4(_hill(x), _hill(y)), _avgu4(_loll(x), _loll(y))); S8(d + 8) = _itoll(_avgu4(_hill(p), _hill(q)), _avgu4(_loll(p), _loll(q)));
        a += as; b += bs; d += ds;
    }
}

#define T 16            /* width of the working blocks */
/* 1 -5 20 20 -5 1 over six groups of four bytes: two pairs of 16-bit sums */
#define TAP(p0, p1, p2, p3, p4, p5, lo, hi) { \
    long long t2_ = _mpyu4ll(p2, k20), t3_ = _mpyu4ll(p3, k20), t1_ = _mpyu4ll(p1, k5), t4_ = _mpyu4ll(p4, k5); \
    lo = _sub2(_add2(_add2(_loll(t2_), _loll(t3_)), _add2(_unpklu4(p0), _unpklu4(p5))), _add2(_loll(t1_), _loll(t4_))); \
    hi = _sub2(_add2(_add2(_hill(t2_), _hill(t3_)), _add2(_unpkhu4(p0), _unpkhu4(p5))), _add2(_hill(t1_), _hill(t4_))); }
#define ROUND5(hi, lo) _spacku4(_shr2(_add2(hi, r16), 5), _shr2(_add2(lo, r16), 5))
/* half a pixel between neighbours at distance st (1 = across, stride = down) */
static void half(const u8 *restrict src, int ss, int st, u8 *restrict dst, int w, int h)
{
    const u32 k20 = 0x14141414, k5 = 0x05050505, r16 = 0x00100010; int x, y;
    for (x = 0; x < w; x += 8) {
        const u8 *restrict s = src + x - 2 * st; u8 *restrict d = dst + x;
        for (y = 0; y < h; y++) {
            long long a = L8(s), b = L8(s + st), c = L8(s + 2 * st), e = L8(s + 3 * st), f = L8(s + 4 * st), g = L8(s + 5 * st); int l0, h0, l1, h1;
            TAP(_loll(a), _loll(b), _loll(c), _loll(e), _loll(f), _loll(g), l0, h0); TAP(_hill(a), _hill(b), _hill(c), _hill(e), _hill(f), _hill(g), l1, h1);
            _amem8(d) = _itoll(ROUND5(h1, l1), ROUND5(h0, l0));
            s += ss; d += T;
        }
    }
}
/* half a pixel both ways: across first (16-bit sums), then down */
static void centre(const u8 *restrict src, int ss, u8 *restrict dst, short *restrict t, int w, int h)
{
    const u32 k20 = 0x14141414, k5 = 0x05050505, r32 = 0x00200020; int x, y;
    for (x = 0; x < w; x += 8) {
        const u8 *restrict s = src + x - 2 - 2 * ss; short *restrict o = t + x;
        for (y = 0; y < h + 5; y++) {
            long long a = L8(s), b = L8(s + 1), c = L8(s + 2), e = L8(s + 3), f = L8(s + 4), g = L8(s + 5); int l0, h0, l1, h1;
            TAP(_loll(a), _loll(b), _loll(c), _loll(e), _loll(f), _loll(g), l0, h0); TAP(_hill(a), _hill(b), _hill(c), _hill(e), _hill(f), _hill(g), l1, h1);
            _amem8(o) = _itoll(h0, l0); _amem8(o + 4) = _itoll(h1, l1);
            s += ss; o += T;
        }
    }
    /* ((a - b) / 4 + (c - b)) / 4 + c is (a - 5b + 20c) / 16 rounded down, all in 16 bits; _sadd2 only bites where the result is past 0..255 anyway */
    for (x = 0; x < w; x += 4) {
        const short *restrict q = t + x; u8 *restrict d = dst + x;
        for (y = 0; y < h; y++) {
            long long p0 = _amem8_const(q), p1 = _amem8_const(q + T), p2 = _amem8_const(q + 2 * T), p3 = _amem8_const(q + 3 * T), p4 = _amem8_const(q + 4 * T), p5 = _amem8_const(q + 5 * T);
            int al = _add2(_loll(p0), _loll(p5)), bl = _add2(_loll(p1), _loll(p4)), cl = _add2(_loll(p2), _loll(p3));
            int ah = _add2(_hill(p0), _hill(p5)), bh = _add2(_hill(p1), _hill(p4)), ch = _add2(_hill(p2), _hill(p3));
            int l = _add2(_shr2(_sadd2(_shr2(_sub2(al, bl), 2), _sub2(cl, bl)), 2), cl), g = _add2(_shr2(_sadd2(_shr2(_sub2(ah, bh), 2), _sub2(ch, bh)), 2), ch);
            _amem4(d) = _spacku4(_shr2(_add2(g, r32), 6), _shr2(_add2(l, r32), 6));
            q += T; d += T;
        }
    }
}
void cp_c64_luma(UWORD8 *s, UWORD8 *d, WORD32 ss, WORD32 ds, WORD32 h, WORD32 w, UWORD8 *tmp, WORD32 dydx)
{
    int dx = dydx & 3, dy = dydx >> 2 & 3; double ba[T * 16 / 8], bb[T * 16 / 8], bt[T * 21 * 2 / 8]; u8 *a = (u8 *)ba, *b = (u8 *)bb;
    (void)tmp;
    if (!dx && !dy) { copy(s, ss, d, ds, w, h); return; }
    if (!dy || !dx) {                                /* on a line between two pixels */
        int st = dy ? ss : 1, q = dy ? dy : dx;
        half(s, ss, st, a, w, h);
        if (q == 2) copy(a, T, d, ds, w, h); else mean(q == 3 ? s + st : s, ss, a, T, d, ds, w, h);
        return;
    }
    if (dx == 2 || dy == 2) {
        centre(s, ss, a, (short *)bt, w, h);
        if (dx == 2 && dy == 2) { copy(a, T, d, ds, w, h); return; }
        if (dx == 2) half(dy == 3 ? s + ss : s, ss, 1, b, w, h); else half(dx == 3 ? s + 1 : s, ss, ss, b, w, h);
    } else { half(dy == 3 ? s + ss : s, ss, 1, a, w, h); half(dx == 3 ? s + 1 : s, ss, ss, b, w, h); }
    mean(a, T, b, T, d, ds, w, h);
}

/* colour: U and V side by side, w pairs, an eighth of a pixel */
void cp_c64_chroma(UWORD8 *src, UWORD8 *dst, WORD32 ss, WORD32 ds, WORD32 dx, WORD32 dy, WORD32 h, WORD32 w)
{
    const u32 A = REP4((8 - dx) * (8 - dy)), B = REP4(dx * (8 - dy)), C = REP4((8 - dx) * dy), D = REP4(dx * dy), r = 0x00200020; int x, y;
    w *= 2;
    if (!dx && !dy) { copy(src, ss, dst, ds, w, h); return; }
    if (w == 4) {
        const u8 *restrict s = src; u8 *restrict d = dst;
        for (y = 0; y < h; y++) {
            long long a = _mpyu4ll(L4(s), A), b = _mpyu4ll(L4(s + 2), B), c = _mpyu4ll(L4(s + ss), C), e = _mpyu4ll(L4(s + ss + 2), D);
            S4(d) = _packl4(_shr2(_add2(_add2(_add2(_hill(a), _hill(b)), _add2(_hill(c), _hill(e))), r), 6), _shr2(_add2(_add2(_add2(_loll(a), _loll(b)), _add2(_loll(c), _loll(e))), r), 6));
            s += ss; d += ds;
        }
        return;
    }
    for (x = 0; x < w; x += 8) {
        const u8 *restrict s = src + x; u8 *restrict d = dst + x;
        for (y = 0; y < h; y++) {
            long long p = L8(s), q = L8(s + 2), m = L8(s + ss), n = L8(s + ss + 2);
            long long a = _mpyu4ll(_loll(p), A), b = _mpyu4ll(_loll(q), B), c = _mpyu4ll(_loll(m), C), e = _mpyu4ll(_loll(n), D);
            long long f = _mpyu4ll(_hill(p), A), g = _mpyu4ll(_hill(q), B), i = _mpyu4ll(_hill(m), C), j = _mpyu4ll(_hill(n), D);
            u32 lo = _packl4(_shr2(_add2(_add2(_add2(_hill(a), _hill(b)), _add2(_hill(c), _hill(e))), r), 6), _shr2(_add2(_add2(_add2(_loll(a), _loll(b)), _add2(_loll(c), _loll(e))), r), 6));
            u32 hi = _packl4(_shr2(_add2(_add2(_add2(_hill(f), _hill(g)), _add2(_hill(i), _hill(j))), r), 6), _shr2(_add2(_add2(_add2(_loll(f), _loll(g)), _add2(_loll(i), _loll(j))), r), 6));
            S8(d) = _itoll(hi, lo);
            s += ss; d += ds;
        }
    }
}

/* clip((pixel * weight + of) >> sh), four bytes with their own weights. 1 = done, 0 = these weights do not fit in bytes.
 * _sadd2: a sum past 16 bits is past 0..255 after the shift as well */
static int weigh(const u8 *restrict src, u8 *restrict dst, int ss, int ds, int w0, int w1, int o0, int o1, int sh, int w, int h)
{
    const u32 wt = REP4(w0) & 0x00ff00ff | REP4(w1) & 0xff00ff00; int x, y, r = sh ? 1 << (sh - 1) : 0; const u32 of = _pack2((o1 << sh) + r, (o0 << sh) + r);
    if (w0 == 1 << sh && w1 == w0 && !o0 && !o1) { copy(src, ss, dst, ds, w, h); return 1; }
    if (w0 >= 0 && w1 >= 0 && w0 <= 128 && w1 <= 128) {
        for (x = 0; x < w; x += 4) { const u8 *restrict s = src + x; u8 *restrict d = dst + x;
            for (y = 0; y < h; y++) { long long p = _mpyu4ll(L4(s), wt); S4(d) = _spacku4(_shr2(_sadd2(_hill(p), of), sh), _shr2(_sadd2(_loll(p), of), sh)); s += ss; d += ds; } }
        return 1;
    }
    if (w0 < -128 || w1 < -128 || w0 > 127 || w1 > 127) return 0;
    for (x = 0; x < w; x += 4) { const u8 *restrict s = src + x; u8 *restrict d = dst + x;
        for (y = 0; y < h; y++) { long long p = _mpysu4ll((int)wt, L4(s)); S4(d) = _spacku4(_shr2(_sadd2(_hill(p), of), sh), _shr2(_sadd2(_loll(p), of), sh)); s += ss; d += ds; } }
    return 1;
}
void cp_c64_copy8(const u8 *s, u8 *d, int n) { int i; const u8 *restrict a = s; u8 *restrict b = d; for (i = 0; i < n; i += 8) S8(b + i) = L8(a + i); }
/* The finished picture for the player: three planes. cp_c64_twice = every colour line twice, as Audi's player wants it. */
int cp_c64_twice;
void cp_c64_out(const u8 *y, const u8 *uv, u8 *yd, u8 *ud, u8 *vd, int w, int h, int ys, int uvs, int yds, int uvds)
{
    int i, j;
    for (i = 0; i < h; i++) { const u8 *restrict s = y + i * ys; u8 *restrict d = yd + i * yds; for (j = 0; j < w; j += 16) { long long a = L8(s + j), b = L8(s + j + 8); S8(d + j) = a; S8(d + j + 8) = b; } }
    for (i = 0; i < h / 2; i++) {
        const u8 *restrict s = uv + i * uvs; int k = cp_c64_twice ? 2 * i : i, up = cp_c64_twice ? uvds : 0; u8 *restrict u = ud + k * uvds, *restrict v = vd + k * uvds;
        #pragma MUST_ITERATE(1,,1)
        for (j = 0; j < w / 2; j += 8) {
            long long a = L8(s + 2 * j), b = L8(s + 2 * j + 8), p = _itoll(_packl4(_hill(b), _loll(b)), _packl4(_hill(a), _loll(a))), q = _itoll(_packh4(_hill(b), _loll(b)), _packh4(_hill(a), _loll(a)));
            S8(u + j) = p; S8(v + j) = q; if (up) { S8(u + j + up) = p; S8(v + j + up) = q; }
        }
    }
}
void cp_c64_weight_luma(UWORD8 *s, UWORD8 *d, WORD32 ss, WORD32 ds, WORD32 sh, WORD32 wt, WORD32 of, WORD32 h, WORD32 w)
{ int k = (short)wt, o = (signed char)of; if (!weigh(s, d, ss, ds, k, k, o, o, sh, w, h)) ih264_weighted_pred_luma(s, d, ss, ds, sh, wt, of, h, w); }
void cp_c64_weight_chroma(UWORD8 *s, UWORD8 *d, WORD32 ss, WORD32 ds, WORD32 sh, WORD32 wt, WORD32 of, WORD32 h, WORD32 w)
{ if (!weigh(s, d, ss, ds, (short)wt, wt >> 16, (signed char)of, (signed char)(of >> 8), sh, w * 2, h)) ih264_weighted_pred_chroma(s, d, ss, ds, sh, wt, of, h, w); }
#endif
