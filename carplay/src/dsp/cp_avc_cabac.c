/* Unpacking the compressed picture data (H.264 9.3, CABAC): the two functions that read a block of coefficients, 4x4 and 8x8.
 * Own code from the public standard, in the shape libavc's decoder calls it, built to keep the TI C64x busy: the range is always kept
 * at 9 bits, everything a state can lead to is one 8-byte load, and the states of the next positions are fetched ahead of time.
 * The same code runs on the PC. */
#include "ih264_typedefs.h"
#include "ih264_macros.h"
#include "ih264_platform_macros.h"
#include "ih264d_structs.h"
#include "ih264d_defs.h"
#include "ih264d_tables.h"
#include "ih264d_parse_cabac.h"
#include "cp_avc_cabac.h"
typedef unsigned int u32; typedef unsigned char u8;
/* s: the four "less probable" ranges, one byte each. n: next state if likely | next state if not << 8 | the likely bit << 16 */
struct st { u32 s, n; };
#ifdef _TMS320C6X
#pragma DATA_ALIGN(T, 8)
#define LMB(x) _lmbd(1, x)
#define BYTE23(x) _extu(x, 24, 1)
#define ONE inline
#else
#define LMB(x) __builtin_clz(x)
#define BYTE23(x) ((x) << 24 >> 1)
#define ONE inline __attribute__((always_inline))
#endif
static struct st T[128];
void cp_cabac_table(void)
{
    int i, q; if (T[1].s) return;
    for (i = 0; i < 128; i++) { const UWORD32 *g = gau4_ih264d_cabac_table[i]; T[i].s = 0; for (q = 0; q < 4; q++) T[i].s |= (g[q] & 255) << 8 * q; T[i].n = (g[0] >> 8 & 127) | (g[0] >> 15 & 127) << 8 | (u32)(i >> 6) << 16; }
}
/* r = range, v = value, both with their 9 bits at the top (r >= 2^31), k = how many bits at the bottom of v are still missing, o = place of the next
 * bit. A decision takes 0 to 7 of them, an even one 1; FILL must come before k can pass 23. Both ways a decision can go are worked out side by side. */
#define FILL { const UWORD32 *w_ = buf + (o >> 5); u32 x_ = w_[0] << (o & 31) | w_[1] >> 1 >> (31 - (o & 31)); v |= x_ >> 1 >> (31 - k); o += k; k = 0; }
#define BIN(sn, bit, next) { u32 l_ = BYTE23((sn).s >> (r >> 26 & 24)), m_ = r - l_, h_ = v >= m_, a_ = ~m_ >> 31, b_ = LMB(l_), e_ = v - m_; \
    bit = (sn).n >> 16 ^ h_; next = h_ ? (sn).n >> 8 : (sn).n; r = h_ ? l_ << b_ : m_ << a_; v = h_ ? e_ << b_ : v << a_; k += h_ ? b_ : a_; }
#define EVEN(bit) { u32 t_ = r >> 1; bit = v >= t_; if (bit) v -= t_; v <<= 1; k++; }
#define ENTER { u32 z_ = LMB(e->u4_code_int_range); r = e->u4_code_int_range << z_; v = e->u4_code_int_val_ofst << z_; k = z_; o = bs->u4_ofst + 23; FILL }
#define LEAVE { FILL e->u4_code_int_range = r; e->u4_code_int_val_ofst = v; bs->u4_ofst = o - 23; }

/* the values of the n coefficients found, last one first */
static ONE WORD16 *levels(bin_ctxt_model_t *c, WORD16 *restrict d, int n, const UWORD32 *restrict buf, u32 *pr, u32 *pv, u32 *pk, u32 *po)
{
    u32 r = *pr, v = *pv, k = *pk, o = *po; int more = 0; u8 *restrict cx = &c->u1_mps_state, *p = cx + 1;
    do {
        u32 b, x, y; int a = 1, neg; struct st t = T[*p];
        if (k > 11) FILL
        BIN(t, b, x) *p = x;
        if (b) {
            u8 *g = cx + 5 + (more > 4 ? 4 : more); t = T[*g];
            for (;;) {
                do {      /* the states behind both answers are fetched before the answer is known */
                    struct st t0 = T[t.n & 127], t1 = T[t.n >> 8 & 127];
                    BIN(t, b, x) a++; t = b ^ (t.n >> 16) ? t1 : t0; y = x & 127; x = t.n;
                } while (b & (a < UCOFF_LEVEL) & (k <= 16));
                if (!(b & (a < UCOFF_LEVEL))) break;
                FILL
            }
            *g = y;
            if (b) {
                int z, i = 0; y = 0; FILL
                do { EVEN(b) i++; } while (b && i < CABAC_BITS_TO_READ);      /* 23 bits at most: exactly what FILL gives */
                z = i - 1; FILL
                for (i = 0; i < z; i++) { EVEN(b) y = y << 1 | b; }
                a = UCOFF_LEVEL + (1 << z) + y; FILL
            }
            more++; p = cx;
        } else if (!more) { if (p < cx + 4) p++; }
        EVEN(neg) *d++ = neg ? -a : a;
    } while (--n > 0);
    *pr = r; *pv = v; *pk = k; *po = o; return d;
}

UWORD8 cp_read_coeff4x4(dec_bit_stream_t *bs, UWORD32 cat, bin_ctxt_model_t *sig, dec_struct_t *dec, bin_ctxt_model_t *coded)
{
    decoding_envirnoment_t *e = &dec->s_cab_dec_env; const UWORD32 *restrict buf = bs->pu4_buffer; u32 r, v, k, o, b, x;
    tu_sblk4x4_coeff_data_t *tu = (tu_sblk4x4_coeff_data_t *)dec->pv_parse_tu_coeff_data; WORD16 *d;
    ENTER
    { struct st t = T[coded->u1_mps_state]; BIN(t, b, x) coded->u1_mps_state = x; }
    if (b) {
        int n = 0, i = 0, last = cat == CHROMA_DC_CTXCAT ? 3 : 15 - ((cat & 1) + (cat >> 2)), first = cat == CHROMA_AC_CTXCAT || cat == LUMA_AC_CTXCAT; u32 map = 0;
        u8 *restrict s = &sig->u1_mps_state, *restrict l = s + LAST_COEFF_CTXT_MINUS_SIG_COEFF_CTXT; struct st t = T[s[0]], u = T[l[0]];
        for (;;) {      /* every position has its own two states */
            u32 b2, x2;
            do {
                struct st t1 = T[s[i + 1] & 127], u1 = T[l[i + 1] & 127]; u32 r0, v0, k0;
                BIN(t, b, x) s[i] = x; r0 = r; v0 = v; k0 = k;
                BIN(u, b2, x2) if (b) l[i] = x2; else { r = r0; v = v0; k = k0; }
                map |= b << i; n += b; b &= b2; i++;
                t = t1; u = u1;
            } while (!b & (i < last) & (k <= 11));
            if (b) break;
            if (i == last) { map |= 1u << i; n++; break; }
            FILL
        }
        tu->u2_sig_coeff_map = map << first;
        d = levels(dec->p_coeff_abs_level_minus1_t[cat], &tu->ai2_level[0], n, buf, &r, &v, &k, &o);
        dec->pv_parse_tu_coeff_data = (u8 *)tu + ALIGN4((u8 *)d - (u8 *)tu); b = 1;
    } else tu->u2_sig_coeff_map = 0;
    LEAVE
    return b;
}

void cp_read_coeff8x8(dec_bit_stream_t *bs, dec_struct_t *dec, dec_mb_info_t *mb)
{
    decoding_envirnoment_t *e = &dec->s_cab_dec_env; const UWORD32 *restrict buf = bs->pu4_buffer; u32 r, v, k, o, b, x, map[2]; int fld = mb->ps_curmb->u1_mb_fld, n = 0, i = 0;
    tu_blk8x8_coeff_data_t *tu = (tu_blk8x8_coeff_data_t *)dec->pv_parse_tu_coeff_data; WORD16 *d;
    const u8 *si = (const u8 *)(fld ? gau1_ih264d_sigcoeff_context_inc_field : gau1_ih264d_sigcoeff_context_inc_frame), *li = (const u8 *)gau1_ih264d_lastcoeff_context_inc;
    u8 *s = &(fld ? dec->s_high_profile.ps_sigcoeff_8x8_field : dec->s_high_profile.ps_sigcoeff_8x8_frame)->u1_mps_state, *l = s + LAST_COEFF_CTXT_MINUS_SIG_COEFF_CTXT_8X8, *p = s;
    map[0] = map[1] = 0;
    ENTER
    for (;;) {          /* positions share states here */
        struct st t = T[*p]; u8 *q = s + si[i + 1];
        if (k > 11) FILL
        BIN(t, b, x) *p = x;
        if (b) { u8 *w = l + li[i]; t = T[*w]; map[i >> 5] |= 1u << (i & 31); n++; BIN(t, b, x) *w = x; if (b) break; }
        p = q;
        if (++i == 63) { map[1] |= 1u << 31; n++; break; }
    }
    tu->au4_sig_coeff_map[0] = map[0]; tu->au4_sig_coeff_map[1] = map[1];
    d = levels(dec->p_coeff_abs_level_minus1_t[LUMA_8X8_CTXCAT], &tu->ai2_level[0], n, buf, &r, &v, &k, &o);
    dec->pv_parse_tu_coeff_data = (u8 *)tu + ALIGN4((u8 *)d - (u8 *)tu);
    LEAVE
}
