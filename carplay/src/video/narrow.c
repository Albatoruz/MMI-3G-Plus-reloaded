/* H.264 Baseline "narrowing": removes macroblock columns on the right and rows at the bottom.
 *
 * The MMI's decoder needs a coded width of 720 or less; Android Auto sends 800x480 with the picture in the
 * top-left 720x432. In CAVLC every context comes from the left and upper neighbours, so for the kept
 * macroblocks almost all bits can be copied. What must be recomputed:
 *   - skip runs and QP deltas (dropped macroblocks lie in between),
 *   - motion vector differences in the last kept column (its upper-right neighbour is gone),
 *   - skipped macroblocks there whose inferred vector changes (written as P_L0_16x16 without residual).
 * Not exact: pixels predicted from the removed area (motion beyond the new edge, upper-right intra pixels,
 * deblocking of the removed edge). The removed area is empty, so this stays small.
 * Plain C89 style for gcc 3.3.5. */
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "narrow.h"

typedef unsigned char u8;
typedef unsigned int u32;
#define MAXMB_W 128
#define MAXMB_H 80

typedef struct { const u8 *p; int bits, pos; } rd_t;            /* rbsp reader */
typedef struct { u8 *p; int cap, n; u32 acc; int nb; int zeros; } wr_t;  /* writer with emulation prevention */

typedef struct { short x, y; } mv_t;
typedef struct {
    int slice;                      /* id of the slice it belongs to, 0 = none */
    u8 intra;
    signed char ref[4];
    mv_t mv[16];                    /* raster 4x4 */
    u8 tc[16], tcc[2][4];           /* total_coeff, raster */
} mb_t;

struct narrow {
    int ow, oh, iw, ih;             /* in macroblocks */
    int vis_w, vis_h;               /* visible size, written as SPS cropping */
    int fn_off, last_fn, last_ref;  /* frame_num shift caused by inserted skip frames */
    int sps_ok, pps_ok;
    int log2_frame_num, poc_type, log2_poc, delta_pic_zero;
    int pic_order_present, num_ref_default, init_qp, deblock_ctrl, redundant_present;
    int slice_id;
    mb_t *mb;
    u8 *rbsp; int rbsp_cap;
    jmp_buf jb; const char *err;
    rd_t r; wr_t w;
    int tables;
    u8 done[16];
};

static void fail(narrow_t *n, const char *m) { n->err = m; longjmp(n->jb, 1); }

/* ---- bits ---- */
static u32 peek(rd_t *r, int k)     /* k <= 24 */
{
    int b = r->pos >> 3, i; u32 v = 0;
    for (i = 0; i < 4; i++) v = (v << 8) | (((b + i) << 3) < r->bits + 8 ? r->p[b + i] : 0);
    v <<= r->pos & 7;
    return k ? v >> (32 - k) : 0;
}
static u32 get(narrow_t *n, int k)
{
    u32 v = 0;
    if (n->r.pos + k > n->r.bits) fail(n, "read past the end");
    while (k > 24) { v = (v << 16) | peek(&n->r, 16); n->r.pos += 16; k -= 16; }
    v = (v << k) | peek(&n->r, k); n->r.pos += k;
    return v;
}
static u32 get_ue(narrow_t *n)
{
    int z = 0;
    while (!get(n, 1)) if (++z > 31) fail(n, "bad exp-golomb");
    return z ? ((1u << z) - 1 + get(n, z)) : 0;
}
static int get_se(narrow_t *n) { u32 k = get_ue(n); return (k & 1) ? (int)((k + 1) >> 1) : -(int)(k >> 1); }

static void putbyte(narrow_t *n, u8 b)
{
    wr_t *w = &n->w;
    if (w->n + 2 > w->cap) fail(n, "output buffer full");
    if (w->zeros >= 2 && b <= 3) { w->p[w->n++] = 3; w->zeros = 0; }
    w->p[w->n++] = b; w->zeros = b ? 0 : w->zeros + 1;
}
static void put(narrow_t *n, u32 v, int k)      /* k <= 24 */
{
    wr_t *w = &n->w;
    w->acc = (w->acc << k) | (v & ((1u << k) - 1)); w->nb += k;
    while (w->nb >= 8) { w->nb -= 8; putbyte(n, (u8)(w->acc >> w->nb)); w->acc &= (1u << w->nb) - 1; }
}
static void put_ue(narrow_t *n, u32 v)
{
    int l = 0; u32 t = v + 1;
    while (t >> (l + 1)) l++;
    put(n, 0, l);
    if (l + 1 > 16) { put(n, t >> 16, l + 1 - 16); put(n, t & 0xffff, 16); } else put(n, t, l + 1);
}
static void put_se(narrow_t *n, int v) { put_ue(n, v > 0 ? (u32)(2 * v - 1) : (u32)(-2 * v)); }
static void copybits(narrow_t *n, int from, int to)
{
    rd_t t = n->r; t.pos = from;
    while (to - t.pos >= 16) { put(n, peek(&t, 16), 16); t.pos += 16; }
    if (to > t.pos) put(n, peek(&t, to - t.pos), to - t.pos);
}
static void trailing(narrow_t *n) { put(n, 1, 1); if (n->w.nb) put(n, 0, 8 - n->w.nb); }

/* ---- CAVLC tables ---- */
static const u8 ct_len[3][68] = {
{1,0,0,0, 6,2,0,0, 8,6,3,0, 9,8,7,5, 10,9,8,6, 11,10,9,7, 13,11,10,8, 13,13,11,9, 13,13,13,10,
 14,14,13,11, 14,14,14,13, 15,15,14,14, 15,15,15,14, 16,15,15,15, 16,16,16,15, 16,16,16,16, 16,16,16,16},
{2,0,0,0, 6,2,0,0, 6,5,3,0, 7,6,6,4, 8,6,6,4, 8,7,7,5, 9,8,8,6, 11,9,9,6, 11,11,11,7,
 12,11,11,9, 12,12,12,11, 12,12,12,11, 13,13,13,12, 13,13,13,13, 13,14,13,13, 14,14,14,13, 14,14,14,14},
{4,0,0,0, 6,4,0,0, 6,5,4,0, 6,5,5,4, 7,5,5,4, 7,5,5,4, 7,6,6,4, 7,6,6,4, 8,7,7,5,
 8,8,7,6, 9,8,8,7, 9,9,8,8, 9,9,9,8, 10,9,9,9, 10,10,10,10, 10,10,10,10, 10,10,10,10}};
static const u8 ct_bits[3][68] = {
{1,0,0,0, 5,1,0,0, 7,4,1,0, 7,6,5,3, 7,6,5,3, 7,6,5,4, 15,6,5,4, 11,14,5,4, 8,10,13,4,
 15,14,9,4, 11,10,13,12, 15,14,9,12, 11,10,13,8, 15,1,9,12, 11,14,13,8, 7,10,9,12, 4,6,5,8},
{3,0,0,0, 11,2,0,0, 7,7,3,0, 7,10,9,5, 7,6,5,4, 4,6,5,6, 7,6,5,8, 15,6,5,4, 11,14,13,4,
 15,10,9,4, 11,14,13,12, 8,10,9,8, 15,14,13,12, 11,10,9,12, 7,11,6,8, 9,8,10,1, 7,6,5,4},
{15,0,0,0, 15,14,0,0, 11,15,13,0, 8,12,14,12, 15,10,11,11, 11,8,9,10, 9,14,13,9, 8,10,9,8, 15,14,13,13,
 11,14,10,12, 15,10,13,12, 11,14,9,12, 8,10,13,8, 13,7,9,12, 9,12,11,10, 5,8,7,6, 1,4,3,2}};
static const u8 cdc_len[20] = {2,0,0,0, 6,1,0,0, 6,6,3,0, 6,7,7,6, 6,8,8,7};
static const u8 cdc_bits[20] = {1,0,0,0, 7,1,0,0, 4,6,1,0, 3,3,2,5, 2,3,2,0};
static const u8 tz_len[15][16] = {
{1,3,3,4,4,5,5,6,6,7,7,8,8,9,9,9},{3,3,3,3,3,4,4,4,4,5,5,6,6,6,6},{4,3,3,3,4,4,3,3,4,5,5,6,5,6},
{5,3,4,4,3,3,3,4,3,4,5,5,5},{4,4,4,3,3,3,3,3,4,5,4,5},{6,5,3,3,3,3,3,3,4,3,6},{6,5,3,3,3,2,3,4,3,6},
{6,4,5,3,2,2,3,3,6},{6,6,4,2,2,3,2,5},{5,5,3,2,2,2,4},{4,4,3,3,1,3},{4,4,2,1,3},{3,3,1,2},{2,2,1},{1,1}};
static const u8 tz_bits[15][16] = {
{1,3,2,3,2,3,2,3,2,3,2,3,2,3,2,1},{7,6,5,4,3,5,4,3,2,3,2,3,2,1,0},{5,7,6,5,4,3,4,3,2,3,2,1,1,0},
{3,7,5,4,6,5,4,3,3,2,2,1,0},{5,4,3,7,6,5,4,3,2,1,1,0},{1,1,7,6,5,4,3,2,1,1,0},{1,1,5,4,3,3,2,1,1,0},
{1,1,1,3,3,2,2,1,0},{1,0,1,3,2,1,1,1},{1,0,1,3,2,1,1},{0,1,1,2,1,3},{0,1,1,1,1},{0,1,1,1},{0,1,1},{0,1}};
static const u8 ctz_len[3][4] = {{1,2,3,3},{1,2,2,0},{1,1,0,0}};
static const u8 ctz_bits[3][4] = {{1,1,1,0},{1,1,0,0},{1,0,0,0}};
static const u8 rb_len[7][16] = {{1,1},{1,2,2},{2,2,2,2},{2,2,2,3,3},{2,2,3,3,3,3},{2,3,3,3,3,3,3},
{3,3,3,3,3,3,3,4,5,6,7,8,9,10,11}};
static const u8 rb_bits[7][16] = {{1,0},{1,1,0},{3,2,1,0},{3,2,1,1,0},{3,2,3,2,1,0},{3,0,1,3,2,5,4},
{7,6,5,4,3,2,1,1,1,1,1,1,1,1,1}};
static const u8 cbp_intra[48] = {47,31,15,0,23,27,29,30,7,11,13,14,39,43,45,46,16,3,5,10,12,19,21,26,28,35,37,42,44,1,2,4,
8,17,18,20,24,6,9,22,25,32,33,34,36,40,38,41};
static const u8 cbp_inter[48] = {0,16,1,2,4,8,32,3,5,10,12,15,47,7,11,13,14,6,9,31,35,37,42,44,33,34,36,40,39,43,45,46,17,
18,20,24,19,21,26,28,23,27,29,30,22,25,38,41};

/* lookup tables: value << 8 | length; 0 = invalid code */
static unsigned short l_ct[3][65536], l_cdc[256], l_tz[15][512], l_ctz[3][8], l_rb[7][2048];
static int tables_ready;
static int fill(unsigned short *t, int tbits, const u8 *len, const u8 *bits, int cnt)
{
    int i, k, used = 0;
    for (i = 0; i < cnt; i++) if (len[i]) {
        int s = tbits - len[i], base = bits[i] << s;
        for (k = 0; k < (1 << s); k++) { if (t[base + k]) return -1; t[base + k] = (unsigned short)(i << 8 | len[i]); used++; }
    }
    return used;
}
static int make_tables(void)
{
    int i, bad = 0;
    if (tables_ready) return 0;
    for (i = 0; i < 3; i++) bad |= fill(l_ct[i], 16, ct_len[i], ct_bits[i], 68) < 0;
    bad |= fill(l_cdc, 8, cdc_len, cdc_bits, 20) < 0;
    for (i = 0; i < 15; i++) bad |= fill(l_tz[i], 9, tz_len[i], tz_bits[i], 16 - i) < 0;
    for (i = 0; i < 3; i++) bad |= fill(l_ctz[i], 3, ctz_len[i], ctz_bits[i], 4 - i) < 0;
    for (i = 0; i < 7; i++) bad |= fill(l_rb[i], 11, rb_len[i], rb_bits[i], i < 6 ? i + 2 : 15) < 0;
    if (bad) return -1;
    tables_ready = 1;
    return 0;
}
static int vlc(narrow_t *n, const unsigned short *t, int tbits)
{
    int e = t[peek(&n->r, tbits)];
    if (!e) fail(n, "invalid VLC code");
    n->r.pos += e & 255;
    if (n->r.pos > n->r.bits) fail(n, "VLC past the end");
    return e >> 8;
}

/* parses one residual block, returns total_coeff. nC = -1: chroma DC */
static int residual(narrow_t *n, int nC, int maxc)
{
    int tok, tc, t1, i, sl, zl;
    if (nC >= 8) {
        tok = (int)get(n, 6);
        if (tok == 3) return 0;
        tc = (tok >> 2) + 1; t1 = tok & 3;
        if (t1 > tc) fail(n, "bad coeff_token");
    } else {
        tok = nC < 0 ? vlc(n, l_cdc, 8) : vlc(n, l_ct[nC < 2 ? 0 : nC < 4 ? 1 : 2], 16);
        tc = tok >> 2; t1 = tok & 3;
        if (!tc) return 0;
    }
    if (tc > maxc) fail(n, "too many coefficients");
    get(n, t1);
    sl = tc > 10 && t1 < 3;
    for (i = t1; i < tc; i++) {
        int prefix = 0, size, code;
        while (!get(n, 1)) if (++prefix > 25) fail(n, "bad level");
        size = (sl == 0 && prefix == 14) ? 4 : prefix >= 15 ? prefix - 3 : sl;
        code = (prefix < 15 ? prefix : 15) << sl;
        if (size) code += (int)get(n, size);
        if (prefix >= 15 && sl == 0) code += 15;
        if (prefix >= 16) code += (1 << (prefix - 3)) - 4096;
        if (i == t1 && t1 < 3) code += 2;
        if (sl == 0) sl = 1;
        if (((code + 2) >> 1) > (3 << (sl - 1)) && sl < 6) sl++;
    }
    zl = 0;
    if (tc < maxc) zl = maxc == 4 ? vlc(n, l_ctz[tc - 1], 3) : vlc(n, l_tz[tc - 1], 9);
    for (i = 0; i < tc - 1 && zl > 0; i++) zl -= vlc(n, l_rb[zl > 6 ? 6 : zl - 1], 11);
    if (zl < 0) fail(n, "bad run_before");
    return tc;
}

/* ---- neighbours ---- */
static mb_t *mbat(narrow_t *n, int x, int y, int limit_w)
{
    mb_t *m;
    if (x < 0 || y < 0 || x >= limit_w) return 0;
    m = &n->mb[y * n->iw + x];
    return m->slice == n->slice_id ? m : 0;
}
static int ctx(int a, int b, int ha, int hb) { return ha && hb ? (a + b + 1) >> 1 : ha ? a : hb ? b : 0; }

/* motion data at 4x4 position (bx,by) relative to macroblock mx,my. returns 0 = not available */
static int motion(narrow_t *n, int mx, int my, int bx, int by, int limit_w, int *ref, mv_t *mv)
{
    mb_t *m;
    if (bx >= 0 && bx < 4 && by >= 0) {
        if (!n->done[by * 4 + bx]) return 0;
        m = &n->mb[my * n->iw + mx];
    } else {
        if (by >= 0 && bx >= 4) return 0;
        if (bx < 0) { mx--; bx += 4; } else if (bx >= 4) { mx++; bx -= 4; }
        if (by < 0) { my--; by += 4; }
        m = mbat(n, mx, my, limit_w);
        if (!m) return 0;
    }
    if (m->intra) { *ref = -1; mv->x = mv->y = 0; return 1; }
    *ref = m->ref[(by >> 1) * 2 + (bx >> 1)]; *mv = m->mv[by * 4 + bx];
    return 1;
}
static int med(int a, int b, int c)
{ int t; if (a > b) { t = a; a = b; b = t; } if (b > c) b = c; return a > b ? a : b; }

/* shape: 0 median, 1 16x8, 2 8x16 */
static mv_t mvpred(narrow_t *n, int mx, int my, int bx, int by, int w, int ref, int shape, int limit_w)
{
    int ra = -1, rb = -1, rc = -1, ha, hb, hc; mv_t a, b, c, z;
    a.x = a.y = b.x = b.y = c.x = c.y = 0;
    ha = motion(n, mx, my, bx - 1, by, limit_w, &ra, &a);
    hb = motion(n, mx, my, bx, by - 1, limit_w, &rb, &b);
    hc = motion(n, mx, my, bx + w, by - 1, limit_w, &rc, &c);
    if (!hc) hc = motion(n, mx, my, bx - 1, by - 1, limit_w, &rc, &c);
    if (shape == 1) { if (by == 0 && rb == ref) return b; if (by == 2 && ra == ref) return a; }
    if (shape == 2) { if (bx == 0 && ra == ref) return a; if (bx == 2 && rc == ref) return c; }
    if (!hb && !hc && ha) return a;
    if ((ra == ref) + (rb == ref) + (rc == ref) == 1) return ra == ref ? a : rb == ref ? b : c;
    z.x = (short)med(a.x, b.x, c.x); z.y = (short)med(a.y, b.y, c.y);
    return z;
}
static mv_t skipmv(narrow_t *n, int mx, int my, int limit_w)
{
    int ra, rb; mv_t a, b, z;
    z.x = z.y = 0;
    if (!motion(n, mx, my, -1, 0, limit_w, &ra, &a) || !motion(n, mx, my, 0, -1, limit_w, &rb, &b)) return z;
    if ((ra == 0 && !a.x && !a.y) || (rb == 0 && !b.x && !b.y)) return z;
    return mvpred(n, mx, my, 0, 0, 4, 0, 0, limit_w);
}
static void setmv(narrow_t *n, mb_t *m, int bx, int by, int w, int h, mv_t v)
{
    int x, y;
    for (y = by; y < by + h; y++) for (x = bx; x < bx + w; x++) { m->mv[y * 4 + x] = v; n->done[y * 4 + x] = 1; }
}

/* ---- slice ---- */
static const u8 zx[16] = {0,1,0,1,2,3,2,3,0,1,0,1,2,3,2,3}, zy[16] = {0,0,1,1,0,0,1,1,2,2,3,3,2,2,3,3};

static void read_residuals(narrow_t *n, mb_t *m, int mx, int my, int cbp, int i16)
{
    mb_t *l = mbat(n, mx - 1, my, n->iw), *t = mbat(n, mx, my - 1, n->iw);
    int i, c, nc = 0;
#define NC_L(x, y) ctx((x) ? m->tc[(y)*4+(x)-1] : l ? l->tc[(y)*4+3] : 0, (y) ? m->tc[(y)*4-4+(x)] : t ? t->tc[12+(x)] : 0, (x) || l, (y) || t)
    if (i16) residual(n, NC_L(0, 0), 16);
    for (i = 0; i < 16; i++) if (cbp & (1 << (i >> 2))) {
        int x = zx[i], y = zy[i];
        m->tc[y * 4 + x] = (u8)residual(n, NC_L(x, y), i16 ? 15 : 16);
    }
    if (cbp >> 4) { residual(n, -1, 4); residual(n, -1, 4); }
    if ((cbp >> 4) == 2) for (c = 0; c < 2; c++) for (i = 0; i < 4; i++) {
        int x = i & 1, y = i >> 1;
        nc = ctx(x ? m->tcc[c][y * 2] : l ? l->tcc[c][y * 2 + 1] : 0, y ? m->tcc[c][x] : t ? t->tcc[c][2 + x] : 0, x || l, y || t);
        m->tcc[c][i] = (u8)residual(n, nc, 15);
    }
}

static int slice(narrow_t *n, int nal_hdr)
{
    int nal_type = nal_hdr & 31, ref_idc = (nal_hdr >> 5) & 3;
    int addr, type, p, hdr_from, hdr_to, fn_pos, fn, num_ref, qp, oqp, oskip = 0, started = 0, total = n->iw * n->ih, i, k;
    addr = (int)get_ue(n); hdr_from = n->r.pos;
    type = (int)get_ue(n) % 5; p = type == 0;
    if (type != 0 && type != 2) fail(n, "slice type not Baseline I/P");
    get_ue(n); fn_pos = n->r.pos; fn = (int)get(n, n->log2_frame_num);
    if (nal_type == 5) n->fn_off = 0;
    fn = (fn + n->fn_off) & ((1 << n->log2_frame_num) - 1);
    n->last_fn = fn; n->last_ref = ref_idc != 0;
    if (nal_type == 5) get_ue(n);
    if (n->poc_type == 0) { get(n, n->log2_poc); if (n->pic_order_present) get_se(n); }
    if (n->poc_type == 1 && !n->delta_pic_zero) { get_se(n); if (n->pic_order_present) get_se(n); }
    if (n->redundant_present) get_ue(n);
    num_ref = n->num_ref_default;
    if (p) {
        if (get(n, 1)) num_ref = (int)get_ue(n) + 1;
        if (get(n, 1)) while ((k = (int)get_ue(n)) != 3) { if (k > 3) fail(n, "bad reordering"); get_ue(n); }
    }
    if (ref_idc) {
        if (nal_type == 5) get(n, 2);
        else if (get(n, 1)) while ((k = (int)get_ue(n)) != 0) { get_ue(n); if (k == 3) get_ue(n); if (k > 6) fail(n, "bad mmco"); }
    }
    qp = oqp = n->init_qp + get_se(n);
    if (n->deblock_ctrl && get_ue(n) != 1) { get_se(n); get_se(n); }
    hdr_to = n->r.pos;
    n->slice_id++;
    if (addr >= total) fail(n, "first_mb out of range");

#define START() if (!started) { started = 1; put_ue(n, (u32)(my * n->ow + mx)); \
        copybits(n, hdr_from, fn_pos); put(n, (u32)fn, n->log2_frame_num); copybits(n, fn_pos + n->log2_frame_num, hdr_to); }
    while (addr < total) {
        int mx, my, keep, start, mbt, cbp, i16 = 0, d; mb_t *m;
        if (p) {
            int run = (int)get_ue(n);
            if (run > total - addr) fail(n, "bad skip run");
            while (run--) {
                mv_t v;
                mx = addr % n->iw; my = addr / n->iw; m = &n->mb[addr]; keep = mx < n->ow && my < n->oh;
                memset(n->done, 0, 16);
                v = skipmv(n, mx, my, n->iw);
                memset(m, 0, sizeof *m); m->slice = n->slice_id;
                if (keep) {
                    mv_t o = v;
                    START();
                    if (mx == n->ow - 1) o = skipmv(n, mx, my, n->ow);
                    if (o.x == v.x && o.y == v.y) oskip++;
                    else {
                        mv_t q = mvpred(n, mx, my, 0, 0, 4, 0, 0, n->ow);
                        put_ue(n, (u32)oskip); oskip = 0;
                        put_ue(n, 0);
                        if (num_ref == 2) put(n, 1, 1); else if (num_ref > 2) put_ue(n, 0);
                        put_se(n, v.x - q.x); put_se(n, v.y - q.y);
                        put_ue(n, 0);           /* coded_block_pattern 0 (inter) */
                    }
                }
                setmv(n, m, 0, 0, 4, 4, v);
                addr++;
            }
            if (n->r.pos >= n->r.bits || addr >= total) break;
        }
        mx = addr % n->iw; my = addr / n->iw; keep = mx < n->ow && my < n->oh;
        if (my >= n->oh) break;                 /* only dropped rows follow */
        m = &n->mb[addr]; memset(m, 0, sizeof *m); m->slice = n->slice_id;
        memset(n->done, 0, 16);
        if (keep) { START(); if (p) { put_ue(n, (u32)oskip); oskip = 0; } }
        start = n->r.pos;
        mbt = (int)get_ue(n);
        if (p && mbt < 5) {                     /* inter */
            int sub[4], nparts = mbt == 0 ? 1 : mbt < 3 ? 2 : 4, refs[4];
            if (mbt >= 3) for (i = 0; i < 4; i++) { sub[i] = (int)get_ue(n); if (sub[i] > 3) fail(n, "bad sub_mb_type"); }
            for (i = 0; i < nparts; i++) {
                refs[i] = 0;
                if (mbt != 4) { if (num_ref == 2) refs[i] = !get(n, 1); else if (num_ref > 2) refs[i] = (int)get_ue(n); }
            }
            for (i = 0; i < 4; i++) m->ref[i] = (signed char)(mbt == 0 ? refs[0] : mbt == 1 ? refs[i >> 1] : mbt == 2 ? refs[i & 1] : refs[i]);
            if (keep) copybits(n, start, n->r.pos);
            for (i = 0; i < nparts; i++) {
                int bx = mbt == 0 || mbt == 1 ? 0 : (i & 1) * 2, by = mbt == 0 || mbt == 2 ? 0 : mbt == 1 ? i * 2 : (i >> 1) * 2;
                int w = mbt < 2 ? 4 : 2, h = mbt == 0 || mbt == 2 ? 4 : 2, s, ns = 1, sw = w, sh = h;
                if (mbt >= 3) { ns = sub[i] == 0 ? 1 : sub[i] == 3 ? 4 : 2; sw = sub[i] < 2 ? 2 : 1; sh = (sub[i] & 1) ? 1 : 2; if (sub[i] == 2) sh = 2; }
                for (s = 0; s < ns; s++) {
                    int x = bx, y = by, shape = mbt == 1 ? 1 : mbt == 2 ? 2 : 0, mvs = n->r.pos; mv_t q, v;
                    if (mbt >= 3) { if (sub[i] == 1) y += s; else if (sub[i] == 2) x += s; else if (sub[i] == 3) { x += s & 1; y += s >> 1; } }
                    q = mvpred(n, mx, my, x, y, sw, refs[i], shape, n->iw);
                    v.x = (short)(q.x + get_se(n)); v.y = (short)(q.y + get_se(n));
                    if (keep) {
                        if (mx == n->ow - 1) {
                            mv_t o = mvpred(n, mx, my, x, y, sw, refs[i], shape, n->ow);
                            put_se(n, v.x - o.x); put_se(n, v.y - o.y);
                        } else copybits(n, mvs, n->r.pos);
                    }
                    setmv(n, m, x, y, sw, sh, v);
                }
            }
            start = n->r.pos;
            k = (int)get_ue(n); if (k > 47) fail(n, "bad cbp");
            cbp = cbp_inter[k];
        } else {
            if (p) mbt -= 5;
            if (mbt > 25) fail(n, "bad mb_type");
            m->intra = 1; m->ref[0] = m->ref[1] = m->ref[2] = m->ref[3] = -1;
            if (mbt == 25) {                    /* I_PCM: byte aligned samples */
                if (keep) put_ue(n, (u32)(p ? 30 : 25));
                n->r.pos = (n->r.pos + 7) & ~7;
                if (keep && n->w.nb) put(n, 0, 8 - n->w.nb);
                if (n->r.pos + 3072 > n->r.bits) fail(n, "short I_PCM");
                if (keep) copybits(n, n->r.pos, n->r.pos + 3072);
                n->r.pos += 3072;
                memset(m->tc, 16, 16); memset(m->tcc, 16, 8);
                addr++;
                if (n->r.pos >= n->r.bits) break;
                continue;
            }
            if (mbt == 0) for (i = 0; i < 16; i++) { if (!get(n, 1)) get(n, 3); }
            get_ue(n);                          /* intra_chroma_pred_mode */
            if (mbt == 0) { k = (int)get_ue(n); if (k > 47) fail(n, "bad cbp"); cbp = cbp_intra[k]; }
            else { i16 = 1; cbp = (((mbt - 1) / 4) % 3) << 4 | (mbt >= 13 ? 15 : 0); }
        }
        if (keep) copybits(n, start, n->r.pos);
        if (cbp || i16) {
            d = get_se(n);
            qp = (qp + d + 52) % 52;
            if (keep) {
                d = qp - oqp; if (d > 25) d -= 52; if (d < -26) d += 52;
                put_se(n, d); oqp = qp;
            }
            start = n->r.pos;
            read_residuals(n, m, mx, my, cbp, i16);
            if (keep) copybits(n, start, n->r.pos);
        }
        addr++;
        if (n->r.pos >= n->r.bits) break;
    }
    if (!started) return 0;
    if (oskip) put_ue(n, (u32)oskip);
    trailing(n);
    return n->w.n;
}

/* ---- parameter sets ---- */
static int sps(narrow_t *n)
{
    int prof, w, h, a, i, c; u32 id;
    prof = (int)get(n, 8); if (prof != 66) fail(n, "not Baseline");
    a = (int)get(n, 8); get(n, 8); id = get_ue(n);
    put(n, 66, 8); put(n, (u32)a | 0x40, 8); put(n, n->ow * n->oh > 1350 ? 31 : 30, 8); put_ue(n, id);      /* level 3.0; 800x480 needs 3.1 */
    a = n->r.pos;
    n->log2_frame_num = (int)get_ue(n) + 4; n->poc_type = (int)get_ue(n);
    if (n->poc_type == 0) n->log2_poc = (int)get_ue(n) + 4;
    else if (n->poc_type == 1) { n->delta_pic_zero = (int)get(n, 1); get_se(n); get_se(n); c = (int)get_ue(n); for (i = 0; i < c; i++) get_se(n); }
    get_ue(n); get(n, 1);
    copybits(n, a, n->r.pos);
    w = (int)get_ue(n) + 1; h = (int)get_ue(n) + 1;
    if (w > MAXMB_W || h > MAXMB_H || w < n->ow || h < n->oh) fail(n, "unexpected picture size");
    if (!get(n, 1)) fail(n, "interlaced");
    put_ue(n, (u32)n->ow - 1); put_ue(n, (u32)n->oh - 1); put(n, 1, 1);
    put(n, get(n, 1), 1);                       /* direct_8x8 */
    if (get(n, 1)) { get_ue(n); get_ue(n); get_ue(n); get_ue(n); }
    i = (n->ow * 16 - n->vis_w) / 2; c = (n->oh * 16 - n->vis_h) / 2;
    if (i || c) { put(n, 1, 1); put_ue(n, 0); put_ue(n, (u32)i); put_ue(n, 0); put_ue(n, (u32)c); }
    else put(n, 0, 1);
    copybits(n, n->r.pos, n->r.bits);           /* VUI */
    trailing(n);
    if (w != n->iw || h != n->ih || !n->mb) {
        free(n->mb); n->iw = w; n->ih = h;
        n->mb = (mb_t *)calloc((size_t)(w * h), sizeof(mb_t));
        if (!n->mb) fail(n, "no memory");
    }
    n->sps_ok = 1;
    return n->w.n;
}
static int pps(narrow_t *n)
{
    int a = n->r.pos;
    get_ue(n); get_ue(n);
    if (get(n, 1)) fail(n, "CABAC");
    n->pic_order_present = (int)get(n, 1);
    if (get_ue(n)) fail(n, "slice groups");
    n->num_ref_default = (int)get_ue(n) + 1; get_ue(n);
    if (get(n, 1)) fail(n, "weighted prediction");
    get(n, 2); n->init_qp = 26 + get_se(n); get_se(n); get_se(n);
    n->deblock_ctrl = (int)get(n, 1); get(n, 1); n->redundant_present = (int)get(n, 1);
    copybits(n, a, n->r.bits); trailing(n);
    n->pps_ok = 1;
    return n->w.n;
}

/* Nothing to cut: only the picture number changes, and it has a fixed length. So the first bytes are written anew
 * and the rest is copied as it is (video chip at 800x480). */
static int same_size(narrow_t *n, const u8 *in, int len, u8 *out, int cap)
{
    u8 h[40]; int i, k = 0, z = 0, t = in[0] & 31, fp, fn, b;
    if (cap < len + 32) fail(n, "output buffer full");
    for (i = 1; i < len && k < 32; i++) {
        if (z >= 2 && in[i] == 3) { z = 0; continue; }
        h[k++] = in[i]; z = in[i] ? 0 : z + 1;
        if (k >= 12 && in[i]) { i++; break; }       /* after a byte that is not zero no escape can span the cut */
    }
    if (i < len && !h[k - 1]) fail(n, "picture header not usable");
    n->r.p = h; n->r.pos = 0; n->r.bits = k * 8; memset(h + k, 0, 8);
    if (get_ue(n) != 0) fail(n, "more than one slice");
    { u32 ty = get_ue(n) % 5; if (ty != 0 && ty != 2) fail(n, "slice type not Baseline I/P"); }
    get_ue(n); fp = n->r.pos; fn = (int)get(n, n->log2_frame_num);
    if (t == 5) n->fn_off = 0;
    fn = (fn + n->fn_off) & ((1 << n->log2_frame_num) - 1);
    n->last_fn = fn; n->last_ref = (in[0] & 0x60) != 0;
    for (b = 0; b < n->log2_frame_num; b++) {
        int at = fp + b, m = 0x80 >> (at & 7);
        if (fn >> (n->log2_frame_num - 1 - b) & 1) h[at >> 3] |= (u8)m; else h[at >> 3] &= (u8)~m;
    }
    for (b = 0; b < k; b++) putbyte(n, h[b]);
    if (n->w.n + len - i > cap) fail(n, "output buffer full");
    memcpy(out + n->w.n, in + i, (size_t)(len - i)); n->w.n += len - i;
    return n->w.n;
}

/* ---- API ---- */
narrow_t *narrow_new(int out_w, int out_h)
{
    narrow_t *n;
    if (make_tables() || (out_w & 15) || (out_h & 15)) return 0;
    n = (narrow_t *)calloc(1, sizeof *n);
    if (n) { n->ow = out_w / 16; n->oh = out_h / 16; n->vis_w = out_w; n->vis_h = out_h; n->err = ""; }
    return n;
}
void narrow_free(narrow_t *n) { if (n) { free(n->mb); free(n->rbsp); free(n); } }
const char *narrow_error(narrow_t *n) { return n->err; }

void narrow_visible(narrow_t *n, int w, int h) { n->vis_w = w & ~1; n->vis_h = h & ~1; }

/* A frame that repeats the previous one (all macroblocks skipped). Later frames get their frame_num shifted.
 * Needs num_ref_frames 1, POC type 2, as Android Auto sends. */
int narrow_repeat(narrow_t *n, u8 *out, int cap)
{
    if (!n->sps_ok || !n->pps_ok || n->poc_type != 2) { n->err = "repeat: stream not suitable"; return -1; }
    memset(&n->w, 0, sizeof n->w); n->w.p = out; n->w.cap = cap;
    if (setjmp(n->jb)) return -1;
    out[0] = 0x41; n->w.n = 1;
    n->last_fn = (n->last_fn + n->last_ref) & ((1 << n->log2_frame_num) - 1); n->last_ref = 1; n->fn_off++;
    put_ue(n, 0); put_ue(n, 5); put_ue(n, 0); put(n, (u32)n->last_fn, n->log2_frame_num);
    if (n->redundant_present) put_ue(n, 0);
    put(n, 0, 1); put(n, 0, 1);                 /* no ref override, no reordering */
    put(n, 0, 1);                               /* sliding window */
    put_se(n, 0);
    if (n->deblock_ctrl) put_ue(n, 1);
    put_ue(n, (u32)(n->ow * n->oh)); trailing(n);
    return n->w.n;
}
/* A plain grey key frame, to start a stream before the phone's next key frame arrives */
int narrow_grey(narrow_t *n, u8 *out, int cap)
{
    int i;
    if (!n->sps_ok || !n->pps_ok || n->poc_type != 2) { n->err = "grey: stream not suitable"; return -1; }
    memset(&n->w, 0, sizeof n->w); n->w.p = out; n->w.cap = cap;
    if (setjmp(n->jb)) return -1;
    out[0] = 0x65; n->w.n = 1; n->last_fn = 0; n->last_ref = 1;
    put_ue(n, 0); put_ue(n, 7); put_ue(n, 0); put(n, 0, n->log2_frame_num); put_ue(n, 1);
    if (n->redundant_present) put_ue(n, 0);
    put(n, 0, 2); put_se(n, 0);
    if (n->deblock_ctrl) put_ue(n, 1);
    for (i = 0; i < n->ow * n->oh; i++) { put_ue(n, 3); put_ue(n, 0); put_se(n, 0); put(n, 1, 1); }
    trailing(n);
    return n->w.n;
}

int narrow_nal(narrow_t *n, const u8 *in, int len, u8 *out, int cap)
{
    int i, z = 0, k = 0, t;
    while (len > 0 && !in[len - 1]) len--;
    if (len < 2) return 0;
    t = in[0] & 31;
    if (t != 1 && t != 5 && t != 7 && t != 8) {
        if (t == 6 || t == 9) return 0;         /* SEI, delimiter: not needed */
        n->err = "unsupported NAL type"; return -1;
    }
    if ((t == 1 || t == 5) && !(n->sps_ok && n->pps_ok)) return 0;
    if ((t == 1 || t == 5) && n->iw == n->ow && n->ih == n->oh) {
        memset(&n->w, 0, sizeof n->w); n->w.p = out; n->w.cap = cap;
        if (cap < 16) { n->err = "output buffer full"; return -1; }
        out[0] = in[0]; n->w.n = 1;
        if (setjmp(n->jb)) return -1;
        return same_size(n, in, len, out, cap);
    }
    if (n->rbsp_cap < len + 8) {
        free(n->rbsp); n->rbsp_cap = len * 2 + 64; n->rbsp = (u8 *)malloc((size_t)n->rbsp_cap);
        if (!n->rbsp) { n->rbsp_cap = 0; n->err = "no memory"; return -1; }
    }
    for (i = 1; i < len; i++) {
        if (z >= 2 && in[i] == 3) { z = 0; continue; }
        n->rbsp[k++] = in[i]; z = in[i] ? 0 : z + 1;
    }
    memset(n->rbsp + k, 0, 8);
    n->r.p = n->rbsp; n->r.pos = 0; n->r.bits = k * 8 - 1;
    while (n->r.bits > 0 && !(n->rbsp[n->r.bits >> 3] & (0x80 >> (n->r.bits & 7)))) n->r.bits--;   /* stop bit */
    memset(&n->w, 0, sizeof n->w); n->w.p = out; n->w.cap = cap;
    if (cap < 16) { n->err = "output buffer full"; return -1; }
    out[0] = in[0]; n->w.n = 1;
    if (setjmp(n->jb)) return -1;
    return t == 7 ? sps(n) : t == 8 ? pps(n) : slice(n, in[0]);
}

int narrow_annexb(narrow_t *n, const u8 *in, int len, u8 *out, int cap)
{
    int i = 0, o = 0;
    while (i + 3 <= len && !(in[i] == 0 && in[i + 1] == 0 && in[i + 2] == 1)) i++;
    while (i + 3 <= len) {
        int s = i + 3, e = s, r;
        while (e + 3 <= len && !(in[e] == 0 && in[e + 1] == 0 && in[e + 2] <= 1)) e++;
        if (e + 3 > len) e = len;
        if (o + 4 > cap) { n->err = "output buffer full"; return -1; }
        r = narrow_nal(n, in + s, e - s, out + o + 4, cap - o - 4);
        if (r < 0) return -1;
        if (r) { out[o] = out[o + 1] = out[o + 2] = 0; out[o + 3] = 1; o += 4 + r; }
        i = e;
        while (i + 3 <= len && !(in[i] == 0 && in[i + 1] == 0 && in[i + 2] == 1)) i++;
    }
    return o;
}
