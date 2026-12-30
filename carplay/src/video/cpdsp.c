#include <string.h>
#include "cpdsp.h"
#define POOL 0x81470000U
#define KEEP 0x80000U
#define NEED 0x900000U
#define CODE 0x60000U          /* the part of our block that never changes on the chip */
static const unsigned at[4] = { 0x808619e8U, 0x808619ecU, 0x80861e1cU, 0x8086208cU }, audi[4] = { 0x0272802aU, 0x02404eeaU, 0x005b8091U, 0x005bca91U };
static unsigned w32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
static void ours(const unsigned char *f, unsigned *w)
{   /* MVK and MVKH of our table's address, and no set-up of DMA channels (we need none) */
    unsigned t = w32(f + 12); w[0] = 0x0200002aU | (t & 0xffff) << 7; w[1] = 0x0200006aU | (t >> 16) << 7; w[2] = w[3] = 1;
}
static int file_ok(const unsigned char *f, unsigned n)
{
    unsigned i, s = 0, len; if (n < 24 || memcmp(f, "CPDS", 4)) return 0;
    len = w32(f + 8); if (len & 3 || len < CODE || len > KEEP - 128 || n != len + 24 || w32(f + 4) != POOL + 128) return 0;
    for (i = 0; i < len; i += 4) s += w32(f + 24 + i);
    for (i = 12; i <= 16; i += 4) if (w32(f + i) < POOL + 128 || w32(f + i) >= POOL + 128 + len || w32(f + i) & 3) return 0;
    return s == w32(f + 20);
}
static int words(const vc_mem *m, const unsigned *w)          /* 0 Audi's, 1 ours, 2 mixed, -1 something else */
{
    int i, a = 0, o = 0; for (i = 0; i < 4; i++) { unsigned v = m->rd(m->u, at[i]); if (v == audi[i]) a++; else if (v == w[i]) o++; else return -1; }
    return a == 4 ? 0 : o == 4 ? 1 : 2;
}
int cpd_load(const vc_mem *m, const unsigned char *f, unsigned n)
{
    unsigned w[4], i, len, head, bad = 0; int s;
    if (!file_ok(f, n)) return 1;
    ours(f, w); len = w32(f + 8); s = words(m, w); if (s < 0) return 2;
    for (i = 0; i < CODE && m->rd(m->u, POOL + 128 + i) == w32(f + 24 + i); i += 4) ;
    if (i < CODE) {                                            /* not there yet. If it is there we never write again: the chip may be using its own copy */
        if (s) return 3;
        i = m->rd(m->u, 0x80a5d214U); if (i < 0x80000000U || i >= 0x82000000U - 64) return 2;
        head = m->rd(m->u, i + 48); 
        if (head == POOL) { if (m->rd(m->u, POOL + 4) < KEEP + NEED + 0x10000U) return 3; }
        else if (head != POOL + KEEP || m->rd(m->u, head + 4) < NEED + 0x10000U) return 3;       /* reserved by an earlier version of ours, not in use now */
        for (i = 0; i < len; i += 4) m->wr(m->u, POOL + 128 + i, w32(f + 24 + i));
        for (i = 0; i < len; i += 4) if (m->rd(m->u, POOL + 128 + i) != w32(f + 24 + i)) return 4;
    }
    for (i = 0; i < 4; i++) { m->wr(m->u, at[i], w[i]); if (m->rd(m->u, at[i]) != w[i]) bad = 1; }
    if (bad) { for (i = 0; i < 4; i++) m->wr(m->u, at[i], audi[i]); return 5; }
    return 0;
}
void cpd_look(const vc_mem *m, const unsigned char *f, struct cpd_look *l)
{
    unsigned w[4], p; int i; memset(l, 0, sizeof *l); ours(f, w); l->state = words(m, w);
    for (i = 0; i < 4; i++) l->w[i] = m->rd(m->u, at[i]);
    l->table = m->rd(m->u, 0x80a5d214U); if (l->table < 0x80000000U || l->table >= 0x82000000U - 64 || l->table & 3) return;
    l->head = p = m->rd(m->u, l->table + 48);
    while (p >= POOL && p < POOL + 0xb90000U && !(p & 7) && l->pieces < 200) { unsigned z = m->rd(m->u, p + 4); l->pieces++; l->total += z; if (z > l->largest) l->largest = z; p = m->rd(m->u, p); }
}
int cpd_off(const vc_mem *m)
{
    int i, bad = 0; for (i = 0; i < 4; i++) { unsigned v = m->rd(m->u, at[i]); if (v == audi[i]) continue; m->wr(m->u, at[i], audi[i]); if (m->rd(m->u, at[i]) != audi[i]) bad = 1; }
    return bad;
}
int cpd_status(const vc_mem *m, const unsigned char *f, struct cpd_stat *s)
{
    unsigned i, *d = (unsigned *)s, a = w32(f + 16); for (i = 0; i < sizeof *s / 4; i++) d[i] = m->rd(m->u, a + 4 * i);
    return s->magic == 0x43504156U ? 0 : -1;
}
const char *cpd_text(int r)
{
    static const char *const t[] = { "in place", "the file is damaged", "Audi's program is not the one we know, nothing changed", "its place in the chip's memory is in use, nothing changed", "the chip did not take it, not switched on", "a word did not stay, all put back" };
    return r >= 0 && r < 6 ? t[r] : "?";
}
