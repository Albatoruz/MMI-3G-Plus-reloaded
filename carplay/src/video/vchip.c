#include <string.h>
#include "vchip.h"
#define LH(l, h) ((unsigned)(l) | (unsigned)(h) << 16)
#define NTSC 0x808f3bb0U        /* the video output's NTSC table in the running DSP */
const vc_word vc_dsp[VC_WORDS] = {
    { 0x80861b58U, 0x0201682aU, 0x0201902aU, "decoder: widest picture 720 -> 800" },
    { 0x80861b44U, 0x0201202aU, 0x0200f02aU, "decoder: highest picture 576 -> 480" },
    { 0x809c0300U, 0x03001728U, 0x030019a8U, "decoder: stream width check" },
    { 0x8093c568U, 720, 800, "decoder: line length" },
    { 0x80860324U, 0x0201682aU, 0x0201902aU, "frame store: line length" },
    { 0x80860330U, 0x0200b42aU, 0x0200c82aU, "frame store: colour line length" },
    { NTSC + 0x30, LH(720, 240), LH(800, 240), "output: field 1" },
    { NTSC + 0x38, LH(720, 240), LH(800, 240), "output: field 2" },
    { NTSC + 0x3c, LH(720, 856), LH(800, 856), "output: line gap" },
    { NTSC + 0x40, LH(720, 1), LH(800, 1), "output: field gap 1" },
    { NTSC + 0x44, LH(720, 21), LH(800, 21), "output: field gap 2" },
    { NTSC + 0x48, LH(360, 263), LH(400, 263), "output: field gap 3" },
    { NTSC + 0x4c, LH(360, 284), LH(400, 284), "output: field gap 4" },
    { NTSC + 0x50, LH(720, 1), LH(800, 1), "output: field gap 5" },
    { NTSC + 0x54, LH(360, 263), LH(400, 263), "output: field gap 6" },
    { NTSC + 0x58, LH(736, 800), LH(816, 856), "output: line sync" },
    { NTSC + 0x5c, LH(736, 4), LH(816, 4), "output: field sync 1" },
    { NTSC + 0x60, LH(736, 7), LH(816, 7), "output: field sync 2" },
    { NTSC + 0x7c, 90, 100, "output: transfer size" },
};
int vc_state(const vc_mem *m)
{
    int i, a = 0, b = 0;
    for (i = 0; i < VC_WORDS; i++) {
        unsigned v = m->rd(m->u, vc_dsp[i].addr);
        if (v == vc_dsp[i].old_v) a++; else if (v == vc_dsp[i].new_v) b++; else return -(i + 1);
    }
    return !b ? 0 : !a ? 1 : 2;
}
int vc_apply(const vc_mem *m, int on)
{
    int i, bad = 0, s = vc_state(m);
    if (s < 0) return -s;
    for (i = 0; i < VC_WORDS; i++) {
        unsigned v = on ? vc_dsp[i].new_v : vc_dsp[i].old_v;
        m->wr(m->u, vc_dsp[i].addr, v);
        if (m->rd(m->u, vc_dsp[i].addr) != v) bad = 1;
    }
    return bad ? -1 : 0;
}
static int rec_ok(const unsigned *w)
{
    return (w[0] == 720 || w[0] == 800) && w[1] >= 470 && w[1] <= 580 && w[2] == 720 && w[3] >= 470 && w[3] <= 580
        && w[4] && !(w[4] & 63) && w[4] < 0x08000000U && (w[5] == 0xc00 || w[5] == 0x600);
}
int vc_find_records(const unsigned char *b, unsigned n, unsigned base, unsigned *out, int max)
{
    unsigned o, w[6]; int k = 0;
    for (o = 0; o + sizeof w <= n; o += 4) {
        memcpy(w, b + o, sizeof w);
        if (rec_ok(w)) { if (k < max) out[k] = base + o; k++; }
    }
    return k;
}
