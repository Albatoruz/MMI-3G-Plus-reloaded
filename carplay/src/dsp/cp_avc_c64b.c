/* More of the heavy steps of H.264 decoding for the TI C64x: smoothing of block edges (H.264 8.7.2) and scaling + inverse transform (8.5.12, 8.5.13).
 * Own code, from the public standard and TI's list of compiler intrinsics. Little endian. dsp/sim/kerntest.c compares every one of them with the plain
 * version on random data. On the PC this file is empty: plain libavc runs there. */
#ifdef _TMS320C6X
#include "ih264_typedefs.h"
#include "ih264_deblk_edge_filters.h"
#include "ih264_trans_quant_itrans_iquant.h"
#include "cp_avc_c64.h"
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned short u16;
#define L4(p) _mem4_const(p)
#define S4(p) _mem4(p)
#define L8(p) _mem8_const(p)
#define S8(p) _mem8(p)
static inline u32 rep(int v) { return _packl4(_pack2(v, v), _pack2(v, v)); }                  /* a byte four times */
static inline u32 two(int a, int b) { u32 h = (a & 255) | (b & 255) << 8; return _pack2(h, h); } /* U and V next to each other */
#define PICK(m, a, b) ((a) & (m) | (b) & ~(m))

/* --- edges: four pixels at a time, P3 P2 P1 P0 | Q0 Q1 Q2 Q3 --- */
/* strength 1 to 3. luma: the second pixels change too. 0 = nothing to do */
static inline int weak(u32 P2, u32 *P1, u32 *P0, u32 *Q0, u32 *Q1, u32 Q2, u32 A, u32 B, u32 t0, int luma)
{
    u32 p1 = *P1, p0 = *P0, q0 = *Q0, q1 = *Q1, F, Mp = 0, Mq = 0, t; int dl, dh, tl, th, k4 = 0x00040004;
    int f = _cmpgtu4(A, _subabs4(p0, q0)) & _cmpgtu4(B, _subabs4(q1, q0)) & _cmpgtu4(B, _subabs4(p1, p0));
    if (!f) return 0;
    F = _xpnd4(f);
    if (luma) { Mp = _xpnd4(_cmpgtu4(B, _subabs4(P2, p0))); Mq = _xpnd4(_cmpgtu4(B, _subabs4(Q2, q0))); t = _sub4(_sub4(t0, Mp), Mq); }     /* minus 255 is plus 1 */
    else t = _add4(t0, 0x01010101);
    dl = _sub2(_unpklu4(q0), _unpklu4(p0)); dh = _sub2(_unpkhu4(q0), _unpkhu4(p0)); dl = _add2(dl, dl); dh = _add2(dh, dh);
    dl = _shr2(_add2(_add2(_add2(dl, dl), _sub2(_unpklu4(p1), _unpklu4(q1))), k4), 3); dh = _shr2(_add2(_add2(_add2(dh, dh), _sub2(_unpkhu4(p1), _unpkhu4(q1))), k4), 3);
    tl = _unpklu4(t); th = _unpkhu4(t); dl = _max2(_min2(dl, tl), _sub2(0, tl)); dh = _max2(_min2(dh, th), _sub2(0, th));
    *P0 = PICK(F, _spacku4(_add2(_unpkhu4(p0), dh), _add2(_unpklu4(p0), dl)), p0);
    *Q0 = PICK(F, _spacku4(_sub2(_unpkhu4(q0), dh), _sub2(_unpklu4(q0), dl)), q0);
    if (luma) {
        u32 a = _avgu4(p0, q0); int al = _unpklu4(a), ah = _unpkhu4(a), el, eh, zl, zh; tl = _unpklu4(t0); th = _unpkhu4(t0); zl = _sub2(0, tl); zh = _sub2(0, th);
        el = _unpklu4(p1); eh = _unpkhu4(p1);
        el = _add2(el, _max2(_min2(_shr2(_sub2(_add2(_unpklu4(P2), al), _add2(el, el)), 1), tl), zl)); eh = _add2(eh, _max2(_min2(_shr2(_sub2(_add2(_unpkhu4(P2), ah), _add2(eh, eh)), 1), th), zh));
        *P1 = PICK(F & Mp, _packl4(eh, el), p1);
        el = _unpklu4(q1); eh = _unpkhu4(q1);
        el = _add2(el, _max2(_min2(_shr2(_sub2(_add2(_unpklu4(Q2), al), _add2(el, el)), 1), tl), zl)); eh = _add2(eh, _max2(_min2(_shr2(_sub2(_add2(_unpkhu4(Q2), ah), _add2(eh, eh)), 1), th), zh));
        *Q1 = PICK(F & Mq, _packl4(eh, el), q1);
    }
    return 1;
}
/* one side of a strength 4 edge: a = the side's own pixels from the edge outwards, b = the other side */
#define SIDE(H, a0, a1, a2, a3, b0, b1, n0, n1, n2, w0) { \
    int x0 = H(a0), x1 = H(a1), x2 = H(a2), x3 = H(a3), y0 = H(b0), y1 = H(b1), s = _add2(_add2(x0, x1), y0), k2 = 0x00020002, k4 = 0x00040004; \
    n0 = _shr2(_add2(_add2(_add2(s, s), _add2(x2, y1)), k4), 3); n1 = _shr2(_add2(_add2(s, x2), k2), 2); \
    n2 = _shr2(_add2(_add2(_add2(_add2(x3, x3), _add2(x2, x2)), _add2(s, x2)), k4), 3); w0 = _shr2(_add2(_add2(_add2(x1, x1), _add2(x0, y1)), k2), 2); }
static inline int strong(u32 *P, u32 *Q, u32 A, u32 B, u32 A4)      /* P[0] next to the edge */
{
    u32 p0 = P[0], p1 = P[1], p2 = P[2], p3 = P[3], q0 = Q[0], q1 = Q[1], q2 = Q[2], q3 = Q[3], F, S, M; int l0, l1, l2, lw, h0, h1, h2, hw;
    int f = _cmpgtu4(A, _subabs4(p0, q0)) & _cmpgtu4(B, _subabs4(q1, q0)) & _cmpgtu4(B, _subabs4(p1, p0));
    if (!f) return 0;
    F = _xpnd4(f); S = _xpnd4(_cmpgtu4(A4, _subabs4(p0, q0))) & F;
    SIDE(_unpklu4, p0, p1, p2, p3, q0, q1, l0, l1, l2, lw) SIDE(_unpkhu4, p0, p1, p2, p3, q0, q1, h0, h1, h2, hw)
    M = S & _xpnd4(_cmpgtu4(B, _subabs4(p2, p0)));
    P[0] = PICK(M, _packl4(h0, l0), PICK(F, _packl4(hw, lw), p0)); P[1] = PICK(M, _packl4(h1, l1), p1); P[2] = PICK(M, _packl4(h2, l2), p2);
    SIDE(_unpklu4, q0, q1, q2, q3, p0, p1, l0, l1, l2, lw) SIDE(_unpkhu4, q0, q1, q2, q3, p0, p1, h0, h1, h2, hw)
    M = S & _xpnd4(_cmpgtu4(B, _subabs4(q2, q0)));
    Q[0] = PICK(M, _packl4(h0, l0), PICK(F, _packl4(hw, lw), q0)); Q[1] = PICK(M, _packl4(h1, l1), q1); Q[2] = PICK(M, _packl4(h2, l2), q2);
    return 1;
}
static inline void strongc(u32 p1, u32 *P0, u32 *Q0, u32 q1, u32 A, u32 B)
{
    u32 p0 = *P0, q0 = *Q0, F; int k2 = 0x00020002, l, h;
    int f = _cmpgtu4(A, _subabs4(p0, q0)) & _cmpgtu4(B, _subabs4(q1, q0)) & _cmpgtu4(B, _subabs4(p1, p0));
    F = _xpnd4(f);
    l = _unpklu4(p1); h = _unpkhu4(p1); *P0 = PICK(F, _packl4(_shr2(_add2(_add2(_add2(h, h), _add2(_unpkhu4(p0), _unpkhu4(q1))), k2), 2), _shr2(_add2(_add2(_add2(l, l), _add2(_unpklu4(p0), _unpklu4(q1))), k2), 2)), p0);
    l = _unpklu4(q1); h = _unpkhu4(q1); *Q0 = PICK(F, _packl4(_shr2(_add2(_add2(_add2(h, h), _add2(_unpkhu4(q0), _unpkhu4(p1))), k2), 2), _shr2(_add2(_add2(_add2(l, l), _add2(_unpklu4(q0), _unpklu4(p1))), k2), 2)), q0);
}
/* four rows of four bytes <-> four columns */
#define TURN(a, b, c, d, w, x, y, z) { u32 e_ = _packl4(b, a), f_ = _packl4(d, c), g_ = _packh4(b, a), h_ = _packh4(d, c); w = _packl4(f_, e_); y = _packh4(f_, e_); x = _packl4(h_, g_); z = _packh4(h_, g_); }

void cp_c64_dlhw(UWORD8 *s, WORD32 n, WORD32 al, WORD32 be, UWORD32 bs, const UWORD8 *tab)
{
    const u32 A = rep(al), B = rep(be); int i;
    for (i = 0; i < 4; i++, s += 4, bs <<= 8) {
        u32 b = bs >> 24, p1, p0, q0, q1; if (!b) continue;
        p1 = L4(s - 2 * n); p0 = L4(s - n); q0 = L4(s); q1 = L4(s + n);
        if (weak(L4(s - 3 * n), &p1, &p0, &q0, &q1, L4(s + 2 * n), A, B, rep(tab[b]), 1)) { S4(s - 2 * n) = p1; S4(s - n) = p0; S4(s) = q0; S4(s + n) = q1; }
    }
}
void cp_c64_dlvw(UWORD8 *s, WORD32 n, WORD32 al, WORD32 be, UWORD32 bs, const UWORD8 *tab)
{
    const u32 A = rep(al), B = rep(be); int i;
    for (i = 0; i < 4; i++, s += 4 * n, bs <<= 8) {
        u32 b = bs >> 24, p3, p2, p1, p0, q0, q1, q2, q3; long long r0, r1, r2, r3; if (!b) continue;
        r0 = L8(s - 4); r1 = L8(s - 4 + n); r2 = L8(s - 4 + 2 * n); r3 = L8(s - 4 + 3 * n);
        TURN(_loll(r0), _loll(r1), _loll(r2), _loll(r3), p3, p2, p1, p0) TURN(_hill(r0), _hill(r1), _hill(r2), _hill(r3), q0, q1, q2, q3)
        if (weak(p2, &p1, &p0, &q0, &q1, q2, A, B, rep(tab[b]), 1)) { u32 a, c, d, e; TURN(p1, p0, q0, q1, a, c, d, e) S4(s - 2) = a; S4(s - 2 + n) = c; S4(s - 2 + 2 * n) = d; S4(s - 2 + 3 * n) = e; }
    }
}
void cp_c64_dlhs(UWORD8 *s, WORD32 n, WORD32 al, WORD32 be)
{
    const u32 A = rep(al), B = rep(be), A4 = rep((al >> 2) + 2); int i;
    for (i = 0; i < 4; i++, s += 4) {
        u32 P[4], Q[4]; P[0] = L4(s - n); P[1] = L4(s - 2 * n); P[2] = L4(s - 3 * n); P[3] = L4(s - 4 * n); Q[0] = L4(s); Q[1] = L4(s + n); Q[2] = L4(s + 2 * n); Q[3] = L4(s + 3 * n);
        if (strong(P, Q, A, B, A4)) { S4(s - n) = P[0]; S4(s - 2 * n) = P[1]; S4(s - 3 * n) = P[2]; S4(s) = Q[0]; S4(s + n) = Q[1]; S4(s + 2 * n) = Q[2]; }
    }
}
void cp_c64_dlvs(UWORD8 *s, WORD32 n, WORD32 al, WORD32 be)
{
    const u32 A = rep(al), B = rep(be), A4 = rep((al >> 2) + 2); int i;
    for (i = 0; i < 4; i++, s += 4 * n) {
        u32 P[4], Q[4]; long long r0 = L8(s - 4), r1 = L8(s - 4 + n), r2 = L8(s - 4 + 2 * n), r3 = L8(s - 4 + 3 * n);
        TURN(_loll(r0), _loll(r1), _loll(r2), _loll(r3), P[3], P[2], P[1], P[0]) TURN(_hill(r0), _hill(r1), _hill(r2), _hill(r3), Q[0], Q[1], Q[2], Q[3])
        if (strong(P, Q, A, B, A4)) { u32 a, b, c, d, e, f, g, h; TURN(P[3], P[2], P[1], P[0], a, b, c, d) TURN(Q[0], Q[1], Q[2], Q[3], e, f, g, h)
            S8(s - 4) = _itoll(e, a); S8(s - 4 + n) = _itoll(f, b); S8(s - 4 + 2 * n) = _itoll(g, c); S8(s - 4 + 3 * n) = _itoll(h, d); }
    }
}
/* colour: U and V side by side */
void cp_c64_dchw(UWORD8 *s, WORD32 n, WORD32 au, WORD32 bu, WORD32 av, WORD32 bv, UWORD32 bs, const UWORD8 *tu, const UWORD8 *tv)
{
    const u32 A = two(au, av), B = two(bu, bv); int i;
    for (i = 0; i < 4; i++, s += 4, bs <<= 8) {
        u32 b = bs >> 24, p1, p0, q0, q1; if (!b) continue;
        p1 = L4(s - 2 * n); p0 = L4(s - n); q0 = L4(s); q1 = L4(s + n);
        if (weak(0, &p1, &p0, &q0, &q1, 0, A, B, two(tu[b], tv[b]), 0)) { S4(s - n) = p0; S4(s) = q0; }
    }
}
void cp_c64_dcvw(UWORD8 *s, WORD32 n, WORD32 au, WORD32 bu, WORD32 av, WORD32 bv, UWORD32 bs, const UWORD8 *tu, const UWORD8 *tv)
{
    const u32 A = two(au, av), B = two(bu, bv); int i;
    for (i = 0; i < 4; i++, s += 2 * n, bs <<= 8) {
        u32 b = bs >> 24, p1, p0, q0, q1; long long r0, r1; if (!b) continue;
        r0 = L8(s - 4); r1 = L8(s - 4 + n); p1 = _pack2(_loll(r1), _loll(r0)); p0 = _packh2(_loll(r1), _loll(r0)); q0 = _pack2(_hill(r1), _hill(r0)); q1 = _packh2(_hill(r1), _hill(r0));
        if (weak(0, &p1, &p0, &q0, &q1, 0, A, B, two(tu[b], tv[b]), 0)) { S4(s - 2) = _pack2(q0, p0); S4(s - 2 + n) = _packh2(q0, p0); }
    }
}
void cp_c64_dchs(UWORD8 *s, WORD32 n, WORD32 au, WORD32 bu, WORD32 av, WORD32 bv)
{
    const u32 A = two(au, av), B = two(bu, bv); int i;
    for (i = 0; i < 4; i++, s += 4) { u32 p0 = L4(s - n), q0 = L4(s); strongc(L4(s - 2 * n), &p0, &q0, L4(s + n), A, B); S4(s - n) = p0; S4(s) = q0; }
}
void cp_c64_dcvs(UWORD8 *s, WORD32 n, WORD32 au, WORD32 bu, WORD32 av, WORD32 bv)
{
    const u32 A = two(au, av), B = two(bu, bv); int i;
    for (i = 0; i < 4; i++, s += 2 * n) {
        long long r0 = L8(s - 4), r1 = L8(s - 4 + n); u32 p1 = _pack2(_loll(r1), _loll(r0)), p0 = _packh2(_loll(r1), _loll(r0)), q0 = _pack2(_hill(r1), _hill(r0)), q1 = _packh2(_hill(r1), _hill(r0));
        strongc(p1, &p0, &q0, q1, A, B); S4(s - 2) = _pack2(q0, p0); S4(s - 2 + n) = _packh2(q0, p0);
    }
}

/* --- scaling and inverse transform, two 16-bit values at a time --- */
/* four coefficients: c * scale * weight, rounded, shifted; the low 16 bits */
static inline long long scale4(const WORD16 *c, const UWORD16 *q, const UWORD16 *w, int up, int rnd, int dn)
{
    long long a = L8(c), s = L8(q), v = L8(w), m0 = _mpy2ll(_loll(s), _loll(v)), m1 = _mpy2ll(_hill(s), _hill(v)), x, y;
    x = _mpy2ll(_loll(a), _pack2(_hill(m0), _loll(m0))); y = _mpy2ll(_hill(a), _pack2(_hill(m1), _loll(m1)));
#define ONE(z) (((int)(z) + rnd) << up >> dn)
    return _itoll(_pack2(ONE(_hill(y)), ONE(_loll(y))), _pack2(ONE(_hill(x)), ONE(_loll(x))));
#undef ONE
}
#define FOUR(a, b, c, d, w, x, y, z) { int e_ = _add2(a, c), f_ = _sub2(a, c), g_ = _sub2(_shr2(b, 1), d), h_ = _add2(b, _shr2(d, 1)); w = _add2(e_, h_); x = _add2(f_, g_); y = _sub2(f_, g_); z = _sub2(e_, h_); }
/* rows in, four rows of rounded differences out (two values in each half) */
static inline void turn4(long long r0, long long r1, long long r2, long long r3, int *restrict o)
{
    const int k = 0x00200020; int a, b, c, d, e, f, g, h, i, j, l, m, n, p, q, r;
    /* columns: (row 1, row 0) and (row 3, row 2) */
    FOUR(_pack2(_loll(r1), _loll(r0)), _packh2(_loll(r1), _loll(r0)), _pack2(_hill(r1), _hill(r0)), _packh2(_hill(r1), _hill(r0)), a, b, c, d)
    FOUR(_pack2(_loll(r3), _loll(r2)), _packh2(_loll(r3), _loll(r2)), _pack2(_hill(r3), _hill(r2)), _packh2(_hill(r3), _hill(r2)), e, f, g, h)
    FOUR(_pack2(b, a), _packh2(b, a), _pack2(f, e), _packh2(f, e), i, j, l, m) FOUR(_pack2(d, c), _packh2(d, c), _pack2(h, g), _packh2(h, g), n, p, q, r)
    o[0] = _shr2(_add2(i, k), 6); o[1] = _shr2(_add2(n, k), 6); o[2] = _shr2(_add2(j, k), 6); o[3] = _shr2(_add2(p, k), 6);
    o[4] = _shr2(_add2(l, k), 6); o[5] = _shr2(_add2(q, k), 6); o[6] = _shr2(_add2(m, k), 6); o[7] = _shr2(_add2(r, k), 6);
}
void cp_c64_it4(WORD16 *s, UWORD8 *p, UWORD8 *o, WORD32 ps, WORD32 os, const UWORD16 *q, const UWORD16 *w, UWORD32 up, WORD16 *t, WORD32 first, WORD16 *dc)
{
    int d[8], rnd = up < 4 ? 1 << (3 - up) : 0, i; long long r0 = scale4(s, q, w, up, rnd, 4); (void)t;
    if (first == 1) r0 = _itoll(_hill(r0), _packhl2(_loll(r0), dc[0]));
    turn4(r0, scale4(s + 4, q + 4, w + 4, up, rnd, 4), scale4(s + 8, q + 8, w + 8, up, rnd, 4), scale4(s + 12, q + 12, w + 12, up, rnd, 4), d);
    for (i = 0; i < 4; i++) { u32 a = L4(p); S4(o) = _spacku4(_add2(_unpkhu4(a), d[2 * i + 1]), _add2(_unpklu4(a), d[2 * i])); p += ps; o += os; }
}
void cp_c64_it4c(WORD16 *s, UWORD8 *p, UWORD8 *o, WORD32 ps, WORD32 os, const UWORD16 *q, const UWORD16 *w, UWORD32 up, WORD16 *t, WORD16 *dc)
{
    int d[8], rnd = up < 4 ? 1 << (3 - up) : 0, i; long long r0 = scale4(s, q, w, up, rnd, 4); (void)t;
    r0 = _itoll(_hill(r0), _packhl2(_loll(r0), dc[0]));
    turn4(r0, scale4(s + 4, q + 4, w + 4, up, rnd, 4), scale4(s + 8, q + 8, w + 8, up, rnd, 4), scale4(s + 12, q + 12, w + 12, up, rnd, 4), d);
    for (i = 0; i < 4; i++) { long long a = L8(p), b = L8(o); const u32 m = 0x00ff00ff; u32 v = _spacku4(_add2(_hill(a) & m, d[2 * i + 1]), _add2(_loll(a) & m, d[2 * i]));
        S8(o) = _itoll(_unpkhu4(v) | _hill(b) & ~m, _unpklu4(v) | _loll(b) & ~m); p += ps; o += os; }
}
static inline int one_dc(int c, int q, int w, int up) { return (c * q * w + (up < 4 ? 1 << (3 - up) : 0)) << up >> 4; }
void cp_c64_it4d(WORD16 *s, UWORD8 *p, UWORD8 *o, WORD32 ps, WORD32 os, const UWORD16 *q, const UWORD16 *w, UWORD32 up, WORD16 *t, WORD32 first, WORD16 *dc)
{
    int v = first ? dc[0] : one_dc(s[0], q[0], w[0], up), i; (void)t; v = (v + 32) >> 6; v = _pack2(v, v);
    for (i = 0; i < 4; i++) { u32 a = L4(p); S4(o) = _spacku4(_add2(_unpkhu4(a), v), _add2(_unpklu4(a), v)); p += ps; o += os; }
}
void cp_c64_it4cd(WORD16 *s, UWORD8 *p, UWORD8 *o, WORD32 ps, WORD32 os, const UWORD16 *q, const UWORD16 *w, UWORD32 up, WORD16 *t, WORD16 *dc)
{
    const u32 m = 0x00ff00ff; int v = (dc[0] + 32) >> 6, i; (void)s; (void)q; (void)w; (void)up; (void)t; v = _pack2(v, v);
    for (i = 0; i < 4; i++) { long long a = L8(p), b = L8(o); u32 c = _spacku4(_add2(_hill(a) & m, v), _add2(_loll(a) & m, v)); S8(o) = _itoll(_unpkhu4(c) | _hill(b) & ~m, _unpklu4(c) | _loll(b) & ~m); p += ps; o += os; }
}
#define EIGHT(w0, w1, w2, w3, w4, w5, w6, w7) \
    int y0 = _add2(w0, w4), y2 = _sub2(w0, w4), y4 = _sub2(_shr2(w2, 1), w6), y6 = _add2(w2, _shr2(w6, 1)); \
    int y1 = _sub2(_sub2(w5, w3), _add2(w7, _shr2(w7, 1))), y3 = _sub2(_add2(w1, w7), _add2(w3, _shr2(w3, 1))); \
    int y5 = _add2(_sub2(w7, w1), _add2(w5, _shr2(w5, 1))), y7 = _add2(_add2(w3, w5), _add2(w1, _shr2(w1, 1))); \
    int z0 = _add2(y0, y6), z1 = _add2(y1, _shr2(y7, 2)), z2 = _add2(y2, y4), z3 = _add2(y3, _shr2(y5, 2)); \
    int z4 = _sub2(y2, y4), z5 = _sub2(_shr2(y3, 2), y5), z6 = _sub2(y0, y6), z7 = _sub2(y7, _shr2(y1, 2)); \
    int x0 = _add2(z0, z7), x1 = _add2(z2, z5), x2 = _add2(z4, z3), x3 = _add2(z6, z1), x4 = _sub2(z6, z1), x5 = _sub2(z4, z3), x6 = _sub2(z2, z5), x7 = _sub2(z0, z7);
void cp_c64_it8(WORD16 *s, UWORD8 *p, UWORD8 *o, WORD32 ps, WORD32 os, const UWORD16 *q, const UWORD16 *w, UWORD32 up, WORD16 *t, WORD32 first, WORD16 *dc)
{
    double bc[16], bd[16]; int *restrict c = (int *)bc, *restrict d = (int *)bd; int rnd = up < 6 ? 1 << (5 - up) : 0, i; (void)t; (void)first; (void)dc;
    { const WORD16 *restrict a = s; const UWORD16 *restrict b = q, *restrict e = w; long long *restrict g = (long long *)bc; for (i = 0; i < 16; i++) g[i] = scale4(a + 4 * i, b + 4 * i, e + 4 * i, up, rnd, 6); }
    for (i = 0; i < 4; i++) {        /* two rows at a time, every value of a row: c[8 * i + 0..3] and + 4..7 */
        const int *restrict a = c + 8 * i; int *restrict b = d + 8 * i;
        EIGHT(_pack2(a[4], a[0]), _packh2(a[4], a[0]), _pack2(a[5], a[1]), _packh2(a[5], a[1]), _pack2(a[6], a[2]), _packh2(a[6], a[2]), _pack2(a[7], a[3]), _packh2(a[7], a[3]))
        b[0] = _pack2(x1, x0); b[1] = _pack2(x3, x2); b[2] = _pack2(x5, x4); b[3] = _pack2(x7, x6); b[4] = _packh2(x1, x0); b[5] = _packh2(x3, x2); b[6] = _packh2(x5, x4); b[7] = _packh2(x7, x6);
    }
    for (i = 0; i < 4; i++) {        /* two columns at a time */
        const int *restrict a = d + i; int *restrict b = c + i; const int k = 0x00200020;
        EIGHT(a[0], a[4], a[8], a[12], a[16], a[20], a[24], a[28])
        b[0] = _shr2(_add2(x0, k), 6); b[4] = _shr2(_add2(x1, k), 6); b[8] = _shr2(_add2(x2, k), 6); b[12] = _shr2(_add2(x3, k), 6); b[16] = _shr2(_add2(x4, k), 6); b[20] = _shr2(_add2(x5, k), 6); b[24] = _shr2(_add2(x6, k), 6); b[28] = _shr2(_add2(x7, k), 6);
    }
    for (i = 0; i < 8; i++) { long long a = L8(p); const int *b = c + 4 * i;
        S8(o) = _itoll(_spacku4(_add2(_unpkhu4(_hill(a)), b[3]), _add2(_unpklu4(_hill(a)), b[2])), _spacku4(_add2(_unpkhu4(_loll(a)), b[1]), _add2(_unpklu4(_loll(a)), b[0]))); p += ps; o += os; }
}
#endif
