/* Compares our C64x steps (cp_avc_c64b.c) with libavc's plain ones on random data, in c64sim. Mailbox 0x87ff0000: 4 = m[1] differences, 3 = end. */
#include <string.h>
#include "ih264_typedefs.h"
#include "cp_avc_c64.h"
static unsigned seed = 1; static unsigned rnd(void) { seed = seed * 1103515245u + 12345; return seed >> 11; }
#pragma DATA_ALIGN(a, 8)
#pragma DATA_ALIGN(b, 8)
static unsigned char a[64 * 40], b[64 * 40], pa[64 * 40]; static short c[64], t[64], dc[4]; static unsigned short q[64], w[64]; static unsigned char ct[8] = {0};
static volatile unsigned *const m = (volatile unsigned *)0x87ff0000;
static unsigned bad, done; 
static void check(int k) { if (memcmp(a, b, sizeof a)) { bad |= 1u << k; } done++; }
static void fill(void)      /* like a picture: levels with small steps, sometimes wild */
{
    int i, base = rnd() & 255, amp = 1 << (rnd() % 8); for (i = 0; i < sizeof a; i++) { int v; if (!(rnd() & 31)) base += (int)(rnd() % (2 * amp + 1)) - amp; v = base + (int)(rnd() % (amp + 1)) - amp / 2; a[i] = b[i] = v < 0 ? 0 : v > 255 ? 255 : v; }
}
int main(void)
{
    int n, i;
    for (n = 0; n < 500; n++) {
        int al = rnd() % 256, be = rnd() % 19, av = rnd() % 256, bv = rnd() % 19, o = 64 * 16 + 16 + (rnd() & 15) * (n & 1); unsigned bs = 0; unsigned char tv[4];
        for (i = 0; i < 4; i++) { bs = bs << 8 | rnd() % 4; ct[i] = i ? rnd() % 26 : 0; tv[i] = i ? rnd() % 26 : 0; }
        fill(); ih264_deblk_luma_horz_bslt4(a + o, 64, al, be, bs, ct); cp_c64_dlhw(b + o, 64, al, be, bs, ct); check(0);
        fill(); ih264_deblk_luma_vert_bslt4(a + o, 64, al, be, bs, ct); cp_c64_dlvw(b + o, 64, al, be, bs, ct); check(1);
        fill(); ih264_deblk_luma_horz_bs4(a + o, 64, al, be); cp_c64_dlhs(b + o, 64, al, be); check(2);
        fill(); ih264_deblk_luma_vert_bs4(a + o, 64, al, be); cp_c64_dlvs(b + o, 64, al, be); check(3);
        fill(); ih264_deblk_chroma_horz_bslt4(a + o, 64, al, be, av, bv, bs, ct, tv); cp_c64_dchw(b + o, 64, al, be, av, bv, bs, ct, tv); check(4);
        fill(); ih264_deblk_chroma_vert_bslt4(a + o, 64, al, be, av, bv, bs, ct, tv); cp_c64_dcvw(b + o, 64, al, be, av, bv, bs, ct, tv); check(5);
        fill(); ih264_deblk_chroma_horz_bs4(a + o, 64, al, be, av, bv); cp_c64_dchs(b + o, 64, al, be, av, bv); check(6);
        fill(); ih264_deblk_chroma_vert_bs4(a + o, 64, al, be, av, bv); cp_c64_dcvs(b + o, 64, al, be, av, bv); check(7);
        {
            int up = rnd() % 9, wm = n % 3 ? 16 : 32, lim = 1500 * 16 / (30 * wm << up), k;      /* a real film never overflows 16 bits */
            for (i = 0; i < 64; i++) { c[i] = lim < 2 || rnd() % 3 ? 0 : (int)(rnd() % (2 * lim + 1)) - lim; q[i] = 10 + rnd() % 20; w[i] = n % 3 ? 16 : 8 + rnd() % 24; }
            if (lim < 2) { c[rnd() & 15] = 1; if (up < 8) c[rnd() & 15] = -1; if (up < 7) c[rnd() & 63] = 1; }
            dc[0] = (int)(rnd() % 8000) - 4000;
            for (k = 0; k < 2; k++) {      /* into the prediction itself, and from another place */
                unsigned char *p = k ? pa + 8 : 0; fill(); memcpy(pa, a, sizeof pa); 
                ih264_iquant_itrans_recon_4x4(c, p ? p : a + o, a + o, 64, 64, q, w, up, t, n & 1, dc); cp_c64_it4(c, p ? p : b + o, b + o, 64, 64, q, w, up, t, n & 1, dc); check(8);
                ih264_iquant_itrans_recon_4x4_dc(c, p ? p : a + o, a + o, 64, 64, q, w, up, t, n & 1, dc); cp_c64_it4d(c, p ? p : b + o, b + o, 64, 64, q, w, up, t, n & 1, dc); check(9);
                fill(); ih264_iquant_itrans_recon_chroma_4x4(c, p ? p : a + o, a + o, 64, 64, q, w, up, t, dc); cp_c64_it4c(c, p ? p : b + o, b + o, 64, 64, q, w, up, t, dc); check(10);
                ih264_iquant_itrans_recon_chroma_4x4_dc(c, p ? p : a + o + 1, a + o + 1, 64, 64, q, w, up, t, dc); cp_c64_it4cd(c, p ? p : b + o + 1, b + o + 1, 64, 64, q, w, up, t, dc); check(11);
                fill(); for (i = 0; i < 64; i++) if (n & 2) c[i] /= 4; ih264_iquant_itrans_recon_8x8(c, p ? p : a + o, a + o, 64, 64, q, w, up, t, 0, dc); cp_c64_it8(c, p ? p : b + o, b + o, 64, 64, q, w, up, t, 0, dc); check(12);
            }
        }
    }
    m[2] = done; m[1] = bad; m[0] = 4; m[0] = 3; for (;;) ;
}
