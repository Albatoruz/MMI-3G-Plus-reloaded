#include "cp_dress.h"
struct bits { unsigned char *b; int n, p, bad; };
static unsigned get(struct bits *s, int k) { unsigned v = 0; while (k--) { if (s->p >= s->n * 8) { s->bad = 1; return 0; } v = v << 1 | (s->b[s->p >> 3] >> (7 - (s->p & 7)) & 1); s->p++; } return v; }
static unsigned ue(struct bits *s) { int z = 0; while (!get(s, 1)) if (s->bad || ++z > 24) { s->bad = 1; return 0; } return (1u << z) - 1 + get(s, z); }
static void put(struct bits *s, unsigned v, int k) { while (k--) { if (s->p >= s->n * 8) { s->bad = 1; return; } if (v >> k & 1) s->b[s->p >> 3] |= 0x80 >> (s->p & 7); s->p++; } }
static void pue(struct bits *s, unsigned v) { int z = 0; v++; while (v >> (z + 1)) z++; put(s, 0, z); put(s, v, z + 1); }
static int copy_ue(struct bits *r, struct bits *w) { unsigned v = ue(r); pue(w, v); return (int)v; }

/* the stand-in for one SPS (without start code); returns its length, 0 = not understood */
static int stand_in(const unsigned char *sps, int n, unsigned char *out, int max)
{
    unsigned char raw[256], o[64]; struct bits r, w; int i, k = 0, prof, level, id, t; 
    for (i = 1; i < n && k < (int)sizeof raw; i++) { if (i + 1 < n && i > 2 && sps[i] == 3 && !sps[i - 1] && !sps[i - 2]) continue; raw[k++] = sps[i]; }
    r.b = raw; r.n = k; r.p = r.bad = 0; for (i = 0; i < (int)sizeof o; i++) o[i] = 0; w.b = o; w.n = sizeof o; w.p = w.bad = 0;
    prof = get(&r, 8); get(&r, 8); level = get(&r, 8); id = ue(&r);
    if (prof == 100) { if (ue(&r) != 1 || ue(&r) || ue(&r)) return 0; get(&r, 1); if (get(&r, 1)) return 0; }   /* only 4:2:0, 8 bits, no own scaling lists */
    else if (prof != 77 && prof != 66) return 0;
    put(&w, 66, 8); put(&w, 0xc0, 8); put(&w, level > 31 ? 31 : level, 8); pue(&w, id);
    copy_ue(&r, &w); t = copy_ue(&r, &w);                              /* frame number, picture order */
    if (t == 0) copy_ue(&r, &w); else if (t != 2) return 0;
    copy_ue(&r, &w); put(&w, get(&r, 1), 1);                           /* reference pictures, gaps */
    copy_ue(&r, &w); copy_ue(&r, &w);                                  /* width and height */
    if (!get(&r, 1)) return 0;                                         /* whole pictures only */
    put(&w, 1, 1); put(&w, get(&r, 1), 1);
    if (get(&r, 1)) { put(&w, 1, 1); for (i = 0; i < 4; i++) copy_ue(&r, &w); } else put(&w, 0, 1);
    put(&w, 0, 1); put(&w, 1, 1);                                      /* no VUI, end */
    if (r.bad || w.bad || max < 1) return 0;
    k = 0; out[k++] = sps[0]; t = 0;
    for (i = 0; i < (w.p + 7) / 8; i++) { if (t == 2 && o[i] <= 3) { if (k >= max) return 0; out[k++] = 3; t = 0; } if (k >= max) return 0; out[k++] = o[i]; t = o[i] ? 0 : t + 1; }
    return k;
}
static int start(const unsigned char *b, int n, int i) { while (i + 3 < n && (b[i] || b[i + 1] || b[i + 2] != 1)) i++; return i + 3 < n ? i : n; }
int cp_dress(const unsigned char *in, int n, unsigned char *out, int max)
{
    int i = start(in, n, 0), o = 0, k, e;
    if (i > max) return -1;
    for (k = 0; k < i; k++) out[o++] = in[k];
    while (i < n) {
        e = start(in, n, i + 3);
        if ((in[i + 3] & 31) == 7) {
            int l = e - i - 3, s; while (l > 1 && !in[i + 3 + l - 1]) l--;
            if (o + 8 > max) return -1;
            out[o] = out[o + 1] = 0; out[o + 2] = 1; s = stand_in(in + i + 3, l, out + o + 3, max - o - 3); if (!s) return -1; o += 3 + s;
            if (o + e - i + 1 > max) return -1;
            out[o++] = 0; out[o++] = 0; out[o++] = 1; out[o++] = (in[i + 3] & 0xe0) | 30; i += 4;
        }
        if (o + e - i > max) return -1;
        while (i < e) out[o++] = in[i++];
    }
    return o;
}
int cp_undress(unsigned char *b, int n)
{
    int i, last = -1, c = 0;
    for (i = start(b, n, 0); i < n; i = start(b, n, i + 3)) {
        int t = b[i + 3] & 31;
        if (t == 7) last = i + 3; else { if (t == 30 && last >= 0) { b[last] |= 31; b[i + 3] = (b[i + 3] & 0xe0) | 7; c++; } last = -1; }
    }
    return c;
}
int cp_is_repeat(const unsigned char *b, int n)
{
    int i, k;
    for (i = start(b, n, 0); i + 3 + CP_REPEAT_LEN <= n; i = start(b, n, i + 3)) {
        if ((b[i + 3] & 31) == 1 || (b[i + 3] & 31) == 5) return 0;
        for (k = 0; k < CP_REPEAT_LEN && b[i + 3 + k] == (unsigned char)CP_REPEAT_NAL[k]; k++) ;
        if (k == CP_REPEAT_LEN) return 1;
    }
    return 0;
}
