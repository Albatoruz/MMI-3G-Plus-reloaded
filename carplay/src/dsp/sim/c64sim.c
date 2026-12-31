/* A small simulator of the TI C64x processor (the MMI's DM642) for this PC. Own code, written from TI's public
 * instruction set description. It reads the listing that TI's dis6x makes of a linked program, runs it clock by
 * clock with the real delay slots, and stops at anything it does not know.
 *   c64sim LISTING STREAM.h264 REFERENCE.yuv [pictures] [cache]     compare each decoded picture, count clocks
 * "cache": also a rough model of the chip's memory waits (see cache()). Not modelled: other programs on the chip. */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint32_t u32; typedef int32_t s32; typedef int64_t s64; typedef uint64_t u64; typedef int16_t s16; typedef uint16_t u16; typedef uint8_t u8; typedef int8_t s8;
#define BASE 0x80000000u
#define SIZE 0x08000000u
#define MBOX 0x87ff0000u
#define STREAM 0x86000000u
static u8 *M;
#define OPS X(ABS)X(ADD)X(ADD2)X(ADD4)X(ADDAB)X(ADDAD)X(ADDAH)X(ADDAW)X(ADDK)X(ADDKPC)X(ADDU)X(AND)X(ANDN)X(AVG2)X(AVGU4)X(B)X(BDEC)X(BITC4)X(BNOP)X(BPOS)X(CLR) \
 X(CMPEQ)X(CMPEQ2)X(CMPEQ4)X(CMPGT)X(CMPGT2)X(CMPGTU)X(CMPGTU4)X(CMPLT)X(CMPLTU)X(CMPLTU4)X(CMPLT2)X(DEAL)X(DOTP2)X(DOTPN2)X(DOTPSU4)X(DOTPUS4)X(DOTPU4)X(EXT)X(EXTU)X(LDB)X(LDBU)X(LDDW)X(LDH)X(LDHU)X(LDNDW)X(LDNW)X(LDW) \
 X(LMBD)X(MAX2)X(MAXU4)X(MIN2)X(MINU4)X(MPY)X(MPY2)X(MPYH)X(MPYHI)X(MPYHL)X(MPYHLU)X(MPYHSLU)X(MPYHU)X(MPYLH)X(MPYLHU)X(MPYLI)X(MPYSU)X(MPYSU4)X(MPYU)X(MPYU4)X(MPYUS)X(MPYUS4)X(MPYHUS)X(MPYHSU)X(MPYLSHU)X(MPYHULS)X(MPYLUHS)X(MV)X(MVC)X(MVD)X(MVK)X(MVKH)X(MVKL)X(NEG)X(NOP)X(NORM)X(NOT)X(OR) \
 X(PACK2)X(PACKH2)X(PACKH4)X(PACKHL2)X(PACKL4)X(PACKLH2)X(ROTL)X(SADD)X(SADD2)X(SADDU4)X(SET)X(SHFL)X(SHL)X(SHLMB)X(SHR)X(SHR2)X(SHRMB)X(SHRU)X(SHRU2)X(SPACK2)X(SPACKU4)X(SSHL)X(SSUB)X(STB)X(STDW)X(STH)X(STNDW)X(STNW)X(STW) \
 X(SUB)X(SUB2)X(SUB4)X(SUBAB)X(SUBABS4)X(SUBAH)X(SUBAW)X(SUBC)X(SUBU)X(SWAP2)X(SWAP4)X(UNPKHU4)X(UNPKLU4)X(XOR)X(XPND2)X(XPND4)X(ZERO)X(SMPY)X(SAT)X(SADDUS2)X(LAST)
enum {
#define X(n) O_##n,
OPS
#undef X
};
static const char *const NM[] = {
#define X(n) #n,
OPS
#undef X
};
enum { NONE, REG, PAIR, IMM, MEM, CTL };
typedef struct { u8 k, r, mode, off_reg, scaled; s32 v; } opnd;      /* r: 0-31 A, 32-63 B; MEM: base r, mode, v or off_reg */
typedef struct { u32 at; u8 op, par, n, cond, neg, x, bad; opnd o[4]; int fn; } ins;
static ins *I; static int NI; static int *at; static int atl[0x10000]; static u32 lww[0x10000];      /* the same for code that runs from the chip's own memory, and its words */
#define CODEAT(a) ((a) - BASE < SIZE ? at[((a) - BASE) / 4] : (a) < 0x40000 ? atl[(a) / 4] - 1 : -1)
/* at[(addr-BASE)/4] = index or -1 */
static char (*FN)[64]; static u32 *FA; static int NF; static u64 *FC, *FS;
static u32 R[64], C[32]; static u32 pcs;
static u64 cyc;
static void die(const char *w, const ins *i) { printf("STOP at %08x (%s) %s, clock %llu\n", i ? i->at : pcs, i ? NM[i->op] : "?", w, (unsigned long long)cyc); exit(2); }

static int reg(const char **p) { const char *s = *p; int b, n; if ((*s != 'A' && *s != 'B') || !isdigit((u8)s[1])) return -1; b = *s == 'B' ? 32 : 0; n = strtol(s + 1, (char **)p, 10); return b + n; }
static opnd operand(const char *s)
{
    opnd o = { 0 }; const char *p = s; int r; char *q;
    if (*s == '*') {
        o.k = MEM; p++;
        if (!strncmp(p, "++", 2)) { o.mode = 2; p += 2; } else if (!strncmp(p, "--", 2)) { o.mode = 3; p += 2; } else if (*p == '+') { o.mode = 0; p++; } else if (*p == '-') { o.mode = 1; p++; }
        r = reg(&p); if (r < 0) return o; o.r = r;
        if (!strncmp(p, "++", 2)) { o.mode = 4; p += 2; } else if (!strncmp(p, "--", 2)) { o.mode = 5; p += 2; }
        if (*p == '[' || *p == '(') { o.scaled = *p == '['; p++; r = reg(&p); if (r >= 0) o.off_reg = r + 1; else o.v = strtol(p, 0, 0); }
        return o;
    }
    r = reg(&p);
    if (r >= 0 && *p == ':') { p++; o.k = PAIR; o.r = reg(&p); return o; }
    if (r >= 0 && !*p) { o.k = REG; o.r = r; return o; }
    q = strstr(s, "= 0x");
    if (q) { o.k = IMM; o.v = (s32)strtoul(q + 2, 0, 16); return o; }
    if (*s == '-' || isdigit((u8)*s)) { o.k = IMM; o.v = *s == '-' ? strtol(s, 0, 0) : (s32)strtoul(s, 0, 0); return o; }
    { static const char *const cn[] = { "AMR", "CSR", "ISR", "ICR", "IER", "ISTP", "IRP", "NRP", "PCE1", "GFPGFR", "IFR" }; int i; for (i = 0; i < 11; i++) if (!strcmp(s, cn[i])) { o.k = CTL; o.r = i; return o; } }
    return o;
}
static void load(const char *f)
{
    FILE *h = fopen(f, "r"); static char l[1024]; int cap = 0, fcap = 0, i;
    if (!h) { printf("no %s\n", f); exit(1); }
    if (!at) { at = malloc(SIZE); memset(at, 255, SIZE); }
    while (fgets(l, sizeof l, h)) {
        u32 a, w; int n; char *p, *q; ins x;
        l[strcspn(l, "\r\n")] = 0;
        if (sscanf(l, "%8x%n", &a, &n) != 1 || n != 8 || (a >= 0x40000 && a < BASE) || a >= BASE + SIZE) continue;
        for (p = l + 8; *p == ' '; p++) ;
        if (*p == '_' || (*p == '.' ) || !isxdigit((u8)*p) || !isxdigit((u8)p[7]) || p[8] != ' ') {      /* a label */
            if (*p == '_' && p[1] != '_' && (q = strchr(p, ':'))) { *q = 0; if (NF == fcap) { fcap = fcap * 2 + 256; FN = realloc(FN, fcap * 64); FA = realloc(FA, fcap * 4); } if (!NF || FA[NF - 1] != a) { snprintf(FN[NF], 64, "%s", p + 1); FA[NF++] = a; } }
            continue;
        }
        w = strtoul(p, 0, 16); if (a < 0x40000) lww[a / 4] = w; else memcpy(M + (a - BASE), &w, 4); p += 8;
        memset(&x, 0, sizeof x); x.at = a; x.fn = NF - 1;
        while (*p == ' ') p++;
        if (!strncmp(p, "||", 2)) { x.par = 1; p += 2; }
        while (*p == ' ') p++;
        if (*p == '[') { const char *c; p++; while (*p == ' ') p++; if (*p == '!') { x.neg = 1; p++; } c = p; x.cond = reg(&c) + 1; p = strchr(p, ']') + 1; while (*p == ' ') p++; }
        if (*p == '.') continue;                      /* .word */
        for (q = p; isalnum((u8)*q); q++) ;
        for (i = 0; i < O_LAST; i++) if (strlen(NM[i]) == (size_t)(q - p) && !strncmp(NM[i], p, q - p)) break;
        x.op = i; if (i == O_LAST) x.bad = 1;
        p = q; if (*p == '.') { while (*p && *p != ' ') { if (*p == 'X') x.x = 1; p++; } }
        while (*p == ' ') p++;
        while (*p && x.n < 4) { q = p; while (*q && *q != ',') q++; i = *q; *q = 0; { char *e = q; while (e > p && e[-1] == ' ') *--e = 0; } x.o[x.n++] = operand(p); if (!i) break; p = q + 1; while (*p == ' ') p++; }
        if (x.op == O_EXT || x.op == O_EXTU || x.op == O_SET || x.op == O_CLR) if (x.n == 4) { x.o[1].v = x.o[1].v << 5 | x.o[2].v; x.o[2] = x.o[3]; x.n = 3; }
        for (i = 0; i < x.n; i++) if (x.o[i].k == NONE) x.bad = 1;
        if (NI == cap) { cap = cap * 2 + 65536; I = realloc(I, cap * sizeof *I); }
        if (a < 0x40000) atl[a / 4] = NI + 1; else at[(a - BASE) / 4] = NI; I[NI++] = x;
    }
    fclose(h); FC = calloc(NF + 1, 8); FS = calloc(NF + 1, 8);
}
/* ---- memory waits, a rough model: L1P 16 KB direct, 32-byte lines; L1D 16 KB two-way, 64-byte lines; the rest of
 * the on-chip memory as a 4-way L2 of 128-byte lines; behind it SDRAM. Assumed: 5 clocks from L2; from SDRAM L2MISS, measured. */
#ifndef L2MISS
#define L2MISS 200     /* measured in the car, 2026-12-30: about 200 clocks for a 128-byte line (64 KB read cold and warm) */
#endif
#ifndef L2BACK
#define L2BACK 100      /* assumed: a changed line written back while the next one is fetched */
#endif
#ifndef L2SETS
#define L2SETS 256       /* 256 sets x 4 x 128 = 128 KB */
#endif
static int usecache; static u32 l1p[512], l1d[128][2], l2[L2SETS][4]; static u8 l1l[128], l2n[L2SETS]; static u64 mP, mD, m2;
static u8 l2d[L2SETS][4]; static u64 mW;      /* changed lines have to go back to the SDRAM before their place is used again */
static u32 mReg[SIZE >> 12][2];      /* misses for every 4 KB, reading and writing */
static u32 fastlo[8], fasthi[8]; static int nfast;      /* what if these places were on the chip? FAST=lo-hi,lo-hi */
static void fastset(void) { char *e = getenv("FAST"); while (e && *e && nfast < 8) { fastlo[nfast] = strtoul(e, &e, 16); fasthi[nfast++] = strtoul(e + 1, &e, 16); if (*e == ',') e++; } }
static int l2go(u32 a, int wr)
{
    { int f; if (a < 0x40000) return 5; for (f = 0; f < nfast; f++) if (a >= fastlo[f] && a < fasthi[f]) return 5; }
    u32 t = a >> 7, s = t % L2SETS; int i, c = 5;
    for (i = 0; i < 4; i++) if (l2[s][i] == t) { l2d[s][i] |= wr; return 5; }
    i = l2n[s]++ & 3; if (l2d[s][i]) { c += L2BACK; mW++; }
    l2[s][i] = t; l2d[s][i] = wr; m2++; mReg[a - BASE < SIZE ? (a - BASE) >> 12 : 0][wr]++; return c + L2MISS;
}
static int l2get(u32 a) { return l2go(a, 0); }
static int l1pget(u32 a) { u32 t = a >> 5, s = t & 511; if (l1p[s] == t) return 0; l1p[s] = t; mP++;
#ifdef CODEFAST
    return 5;
#endif
    return l2get(a); }
static int l1dget(u32 a, int wr) { u32 t = a >> 6, s = t & 127; int i; for (i = 0; i < 2; i++) if (l1d[s][i] == t) { l1l[s] = !i; return 0; } if (wr) return l2go(a, 1) - 5; i = l1l[s]; l1d[s][i] = t; l1l[s] = !i; mD++; return l2get(a); }

typedef struct { u8 r; u32 v; } wr; static wr W[8][24]; static int WN[8];
static u64 lastw[64];       /* clock at which a register got its value from a one-clock instruction: reading it across costs one clock */
static void put(int d, int r, u32 v) { int s = (cyc + 1 + d) & 7; W[s][WN[s]].r = r; W[s][WN[s]++].v = v; }
#define RD(x) ((x).k == IMM ? (u32)(x).v : R[(x).r])
static s64 L(opnd o, int sg) { u64 v; if (o.k != PAIR) return sg ? (s64)(s32)RD(o) : (s64)(u64)RD(o); v = (u64)(R[o.r + 1] & 255) << 32 | R[o.r]; return sg ? (s64)(v << 24) >> 24 : (s64)v; }
static void putL(int d, opnd o, s64 v) { if (o.k == PAIR) { put(d, o.r, (u32)v); put(d, o.r + 1, (u32)(v >> 32) & 255); } else put(d, o.r, (u32)v); }
static u8 *(*other)(u32 a);      /* memory outside the SDRAM, when a test wants it */
static u8 *mem(u32 a, const ins *i) { if (other && a < BASE) { u8 *p = other(a); if (p) return p; } if (a - BASE >= SIZE - 8) die("memory outside the chip", i); return M + (a - BASE); }
static s32 sat16(s32 v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static s32 satu8(s32 v) { return v > 255 ? 255 : v < 0 ? 0 : v; }
static s32 sat32(s64 v) { return v > INT32_MAX ? INT32_MAX : v < INT32_MIN ? INT32_MIN : (s32)v; }
#define H(v) ((s16)((v) >> 16))
#define LO(v) ((s16)(v))
#define UH(v) ((u16)((v) >> 16))
#define UL(v) ((u16)(v))
#define BY(v,n) ((u8)((v) >> (8 * (n))))
#define P2(h,l) ((u32)(u16)(h) << 16 | (u16)(l))
static u32 bybyte(u32 a, u32 b, int op) { u32 r = 0; int n; for (n = 0; n < 4; n++) { s32 x = BY(a, n), y = BY(b, n), v = op == 0 ? x + y : op == 1 ? x - y : op == 2 ? (x > y ? x : y) : op == 3 ? (x < y ? x : y) : op == 4 ? abs(x - y) : op == 5 ? (x + y + 1) >> 1 : op == 6 ? satu8(x + y) : 0; r |= (u32)(v & 255) << 8 * n; } return r; }

static int nops; static u64 brt; static u32 brto; static struct { u64 t; u32 to; } BQ[8]; static unsigned bi, bo;
static int out(void); static u64 total_stall;
static void branch(u32 to) { BQ[bi % 8].t = cyc + 6; BQ[bi++ % 8].to = to; }
static int run1(const ins *i)
{
    const opnd *o = i->o; u32 a, b; opnd d = i->n ? o[i->n - 1] : (opnd){ 0 }; int stall = 0, n;
    if (i->cond && ((R[i->cond - 1] != 0) == i->neg)) { if (i->op == O_BNOP) nops = i->o[1].v; if (i->op == O_ADDKPC) nops = i->o[2].v; return 0; }   /* not done, but it still waits */
    if (i->bad) die("instruction not known", i);
    if (i->x) for (n = 0; n < i->n - 1; n++) if ((o[n].k == REG || o[n].k == PAIR) && (o[n].r >> 5) != (d.r >> 5) && lastw[o[n].r] == cyc) stall = 1;
    a = i->n > 0 && o[0].k != MEM ? RD(o[0]) : 0; b = i->n > 1 && o[1].k != MEM ? RD(o[1]) : 0;
#define ONE(v) put(0, d.r, (u32)(v)); break
#define MUL(v) put(1, d.r, (u32)(v)); break
#define MU4(v) put(3, d.r, (u32)(v)); break
    switch (i->op) {
    case O_NOP: if (i->n) nops = o[0].v - 1; break;
    case O_MV: if (d.k == PAIR) { put(0, d.r, R[o[0].r]); put(0, d.r + 1, R[o[0].r + 1]); break; } ONE(a);
    case O_MVK: case O_MVKL: ONE(a);
    case O_MVKH: ONE((a & 0xffff0000) | (R[d.r] & 0xffff));
    case O_MVC: if (d.k == CTL) C[d.r] = a; else put(0, d.r, C[o[0].r]); break;
    case O_MVD: MU4(a);
    case O_ZERO: if (d.k == PAIR) put(0, d.r + 1, 0); ONE(0);
    case O_ABS: if (o[0].k == PAIR) { s64 v = L(o[0], 1); putL(0, d, v < 0 ? -v : v); break; } ONE(a == 0x80000000u ? 0x7fffffff : (u32)abs((s32)a));
    case O_ADD: if (o[0].k == PAIR || o[1].k == PAIR || d.k == PAIR) { putL(0, d, L(o[0], 1) + L(o[1], 1)); break; } ONE(a + b);
    case O_SUB: if (o[0].k == PAIR || o[1].k == PAIR || d.k == PAIR) { putL(0, d, L(o[0], 1) - L(o[1], 1)); break; } ONE(a - b);
    case O_ADDU: putL(0, d, L(o[0], 0) + L(o[1], 0)); break;
    case O_SUBU: putL(0, d, L(o[0], 0) - L(o[1], 0)); break;
    case O_NEG: if (d.k == PAIR) { putL(0, d, -L(o[0], 1)); break; } ONE(0 - a);
    case O_ADDK: ONE(R[d.r] + a);
    case O_ADDKPC: nops = o[2].v; put(0, o[1].r, a); break;
    case O_ADDAB: ONE(a + b); case O_ADDAH: ONE(a + (b << 1)); case O_ADDAW: ONE(a + (b << 2)); case O_ADDAD: ONE(a + (b << 3));
    case O_SUBAB: ONE(a - b); case O_SUBAH: ONE(a - (b << 1)); case O_SUBAW: ONE(a - (b << 2));
    case O_AND: ONE(a & b); case O_ANDN: ONE(a & ~b); case O_OR: ONE(a | b); case O_XOR: ONE(a ^ b); case O_NOT: ONE(~a);
    case O_SUBC: ONE((s32)(a - b) >= 0 ? (a - b) << 1 | 1 : a << 1);
    case O_CMPEQ: ONE(L(o[0], 1) == L(o[1], 1));
    case O_CMPGT: ONE(L(o[0], 1) > L(o[1], 1)); case O_CMPLT: ONE(L(o[0], 1) < L(o[1], 1));
    case O_CMPGTU: ONE((u64)L(o[0], 0) > (u64)L(o[1], 0)); case O_CMPLTU: ONE((u64)L(o[0], 0) < (u64)L(o[1], 0));
    case O_CMPEQ2: ONE((H(a) == H(b)) << 1 | (LO(a) == LO(b))); case O_CMPGT2: ONE((H(a) > H(b)) << 1 | (LO(a) > LO(b))); case O_CMPLT2: ONE((H(a) < H(b)) << 1 | (LO(a) < LO(b)));
    case O_CMPEQ4: { u32 r = 0; for (n = 0; n < 4; n++) r |= (u32)(BY(a, n) == BY(b, n)) << n; ONE(r); }
    case O_CMPGTU4: { u32 r = 0; for (n = 0; n < 4; n++) r |= (u32)(BY(a, n) > BY(b, n)) << n; ONE(r); }
    case O_CMPLTU4: { u32 r = 0; for (n = 0; n < 4; n++) r |= (u32)(BY(a, n) < BY(b, n)) << n; ONE(r); }
    case O_SHL: case O_SSHL: b &= 63; if (i->op == O_SSHL) { ONE(sat32((s64)(s32)a << (b & 31))); }
        if (d.k == PAIR) { s64 v = L(o[0], 1); putL(0, d, b > 39 ? 0 : (s64)((u64)v << b)); break; } ONE(b > 31 ? 0 : a << b);
    case O_SHR: b &= 63; if (d.k == PAIR) { putL(0, d, L(o[0], 1) >> (b > 39 ? 40 : b)); break; } ONE((s32)a >> (b > 31 ? 31 : b));
    case O_SHRU: b &= 63; if (d.k == PAIR) { putL(0, d, b > 39 ? 0 : (s64)((u64)L(o[0], 0) >> b)); break; } ONE(b > 31 ? 0 : a >> b);
    case O_EXT: case O_EXTU: case O_SET: case O_CLR: { u32 x, y, v;       /* two constants are packed into one by load() */
        x = i->n == 3 && o[1].k == REG ? b >> 5 & 31 : (u32)o[1].v >> 5; y = i->n == 3 && o[1].k == REG ? b & 31 : (u32)o[1].v & 31;
        if (i->op == O_EXT) { ONE((s32)(a << x) >> y); } if (i->op == O_EXTU) { ONE((a << x) >> y); }
        v = y < x ? 0 : (0xffffffffu >> (31 - y)) & (0xffffffffu << x); ONE(i->op == O_SET ? a | v : a & ~v); }
    case O_LMBD: { u32 v = (a & 1) ? b : ~b; n = 0; while (n < 32 && !(v & 0x80000000u)) { v = v << 1 ; n++; } if (n > 32) n = 32; ONE(n); }
    case O_NORM: { s64 v = L(o[0], 1); int w = o[0].k == PAIR ? 40 : 32; for (n = 0; n < w - 1 && ((v >> (w - 1)) & 1) == ((v >> (w - 2 - n)) & 1); n++) ; ONE(n); }
    case O_ADD2: ONE(P2(H(a) + H(b), LO(a) + LO(b))); case O_SUB2: ONE(P2(H(a) - H(b), LO(a) - LO(b)));
    case O_SADD2: ONE(P2(sat16(H(a) + H(b)), sat16(LO(a) + LO(b)))); case O_SADDUS2: ONE(P2(H(b) + UH(a) > 65535 ? 65535 : H(b) + UH(a) < 0 ? 0 : H(b) + UH(a), LO(b) + UL(a) > 65535 ? 65535 : LO(b) + UL(a) < 0 ? 0 : LO(b) + UL(a)));
    case O_MAX2: ONE(P2(H(a) > H(b) ? H(a) : H(b), LO(a) > LO(b) ? LO(a) : LO(b))); case O_MIN2: ONE(P2(H(a) < H(b) ? H(a) : H(b), LO(a) < LO(b) ? LO(a) : LO(b)));
    case O_ADD4: ONE(bybyte(a, b, 0)); case O_SUB4: ONE(bybyte(a, b, 1)); case O_MAXU4: ONE(bybyte(a, b, 2)); case O_MINU4: ONE(bybyte(a, b, 3)); case O_SUBABS4: ONE(bybyte(a, b, 4)); case O_SADDU4: ONE(bybyte(a, b, 6));
    case O_AVGU4: MUL(bybyte(a, b, 5)); case O_AVG2: MUL(P2((H(a) + H(b) + 1) >> 1, (LO(a) + LO(b) + 1) >> 1));
    case O_SADD: ONE(sat32((s64)(s32)a + (s32)b)); case O_SSUB: ONE(sat32((s64)(s32)a - (s32)b)); case O_SAT: ONE(sat32(L(o[0], 1)));
    case O_SHR2: b &= 31; ONE(P2(H(a) >> (b > 15 ? 15 : b), LO(a) >> (b > 15 ? 15 : b))); case O_SHRU2: b &= 31; ONE(b > 15 ? 0 : P2(UH(a) >> b, UL(a) >> b));
    case O_PACK2: ONE(P2(LO(a), LO(b))); case O_PACKH2: ONE(P2(H(a), H(b))); case O_PACKHL2: ONE(P2(H(a), LO(b))); case O_PACKLH2: ONE(P2(LO(a), H(b)));
    case O_PACKL4: ONE((u32)BY(a, 2) << 24 | BY(a, 0) << 16 | BY(b, 2) << 8 | BY(b, 0)); case O_PACKH4: ONE((u32)BY(a, 3) << 24 | BY(a, 1) << 16 | BY(b, 3) << 8 | BY(b, 1));
    case O_SPACK2: ONE(P2(sat16((s32)a), sat16((s32)b))); case O_SPACKU4: ONE((u32)satu8(H(a)) << 24 | satu8(LO(a)) << 16 | satu8(H(b)) << 8 | satu8(LO(b)));
    case O_UNPKHU4: ONE((u32)BY(a, 3) << 16 | BY(a, 2)); case O_UNPKLU4: ONE((u32)BY(a, 1) << 16 | BY(a, 0));
    case O_SWAP2: ONE(a >> 16 | a << 16); case O_SWAP4: ONE((u32)BY(a, 2) << 24 | (u32)BY(a, 3) << 16 | BY(a, 0) << 8 | BY(a, 1));
    case O_SHLMB: ONE(b << 8 | a >> 24); case O_SHRMB: ONE(b >> 8 | a << 24);
    case O_ROTL: b &= 31; MUL(b ? a << b | a >> (32 - b) : a);
    case O_XPND4: { u32 r = 0; for (n = 0; n < 4; n++) if (a >> n & 1) r |= 255u << 8 * n; MUL(r); } case O_XPND2: MUL((a & 2 ? 0xffff0000u : 0) | (a & 1 ? 0xffff : 0));
    case O_BITC4: { u32 r = 0; for (n = 0; n < 4; n++) r |= (u32)__builtin_popcount(BY(a, n)) << 8 * n; MUL(r); }
    case O_SHFL: { u32 r = 0; for (n = 0; n < 16; n++) r |= (a >> n & 1) << 2 * n | (a >> (16 + n) & 1) << (2 * n + 1); MUL(r); } case O_DEAL: { u32 r = 0; for (n = 0; n < 16; n++) r |= (a >> 2 * n & 1) << n | (a >> (2 * n + 1) & 1) << (16 + n); MUL(r); }
    case O_MPY: MUL(LO(a) * LO(b)); case O_MPYH: MUL(H(a) * H(b)); case O_MPYHL: MUL(H(a) * LO(b)); case O_MPYLH: MUL(LO(a) * H(b));
    case O_MPYU: MUL((u32)UL(a) * UL(b)); case O_MPYHU: MUL((u32)UH(a) * UH(b)); case O_MPYHLU: MUL((u32)UH(a) * UL(b)); case O_MPYLHU: MUL((u32)UL(a) * UH(b));
    case O_MPYSU: MUL(LO(a) * (s32)UL(b)); case O_MPYUS: MUL((s32)UL(a) * LO(b)); case O_MPYHSU: MUL(H(a) * (s32)UH(b)); case O_MPYHUS: MUL((s32)UH(a) * H(b));
    case O_MPYHSLU: MUL(H(a) * (s32)UL(b)); case O_MPYLSHU: MUL(LO(a) * (s32)UH(b)); case O_MPYHULS: MUL((s32)UH(a) * LO(b)); case O_MPYLUHS: MUL((s32)UL(a) * H(b));
    case O_SMPY: { s32 v = LO(a) * LO(b); MUL(v == 0x40000000 ? 0x7fffffff : v << 1); }
    case O_MPYLI: { s64 v = (s64)LO(a) * (s32)b; put(3, d.r, (u32)v); put(3, d.r + 1, (u32)(v >> 32)); break; } case O_MPYHI: { s64 v = (s64)H(a) * (s32)b; put(3, d.r, (u32)v); put(3, d.r + 1, (u32)(v >> 32)); break; }
    case O_MPY2: put(3, d.r, (u32)(LO(a) * LO(b))); put(3, d.r + 1, (u32)(H(a) * H(b))); break;
    case O_MPYU4: put(3, d.r, P2(BY(a, 1) * BY(b, 1), BY(a, 0) * BY(b, 0))); put(3, d.r + 1, P2(BY(a, 3) * BY(b, 3), BY(a, 2) * BY(b, 2))); break;
    case O_MPYUS4: { u32 t = a; a = b; b = t; } /* fall through */
    case O_MPYSU4: put(3, d.r, P2((s8)BY(a, 1) * BY(b, 1), (s8)BY(a, 0) * BY(b, 0))); put(3, d.r + 1, P2((s8)BY(a, 3) * BY(b, 3), (s8)BY(a, 2) * BY(b, 2))); break;
    case O_DOTP2: MU4(LO(a) * LO(b) + H(a) * H(b)); case O_DOTPN2: MU4(H(a) * H(b) - LO(a) * LO(b));
    case O_DOTPU4: { u32 r = 0; for (n = 0; n < 4; n++) r += BY(a, n) * BY(b, n); MU4(r); }
    case O_DOTPUS4: { u32 t = a; a = b; b = t; } /* fall through */
    case O_DOTPSU4: { s32 r = 0; for (n = 0; n < 4; n++) r += (s8)BY(a, n) * BY(b, n); MU4(r); }
    case O_B: branch(a); break;
    case O_BNOP: branch(a); nops = o[1].v; break;
    case O_BDEC: if ((s32)R[d.r] >= 0) { branch(a); put(0, d.r, R[d.r] - 1); } break;
    case O_BPOS: if ((s32)R[d.r] >= 0) branch(a); break;
    default: {      /* loads and stores */
        int ld = i->op == O_LDB || i->op == O_LDBU || i->op == O_LDH || i->op == O_LDHU || i->op == O_LDW || i->op == O_LDNW || i->op == O_LDDW || i->op == O_LDNDW;
        const opnd *m = &o[ld ? 0 : 1], *t = &o[ld ? 1 : 0]; u32 off, ad, z = 1; u8 *p; u32 v[2];
        switch (i->op) { case O_LDH: case O_LDHU: case O_STH: z = 2; break; case O_LDW: case O_LDNW: case O_STW: case O_STNW: z = 4; break; case O_LDDW: case O_LDNDW: case O_STDW: case O_STNDW: z = 8; }
        if (m->k != MEM) die("instruction not known", i);
        off = m->off_reg ? R[m->off_reg - 1] : (u32)m->v; if (m->scaled) off *= z;
        ad = R[m->r]; if (m->mode == 0 || m->mode == 2) ad += off; if (m->mode == 1 || m->mode == 3) ad -= off;
        if (m->mode >= 2) put(0, m->r, m->mode < 4 ? ad : m->mode == 4 ? ad + off : ad - off);
        if (ad % z && i->op != O_LDNW && i->op != O_LDNDW && i->op != O_STNW && i->op != O_STNDW) die("odd address", i);
        p = mem(ad, i); if (usecache) stall += l1dget(ad, !ld);
        if (ld) { switch (i->op) { case O_LDB: put(4, t->r, (u32)(s8)*p); break; case O_LDBU: put(4, t->r, *p); break; case O_LDH: put(4, t->r, (u32)(s16)(p[0] | p[1] << 8)); break; case O_LDHU: put(4, t->r, p[0] | p[1] << 8); break;
            default: memcpy(v, p, z); put(4, t->r, v[0]); if (z == 8) put(4, t->r + 1, v[1]); } }
        else { v[0] = R[t->r]; v[1] = z == 8 ? R[t->r + 1] : 0; memcpy(p, v, z); if (ad == MBOX && out()) return -1; }
    } }
    return stall;
}
static FILE *ref; static int pics, wrong, maxp; static u64 c0, cmin = ~0ull, cmax;
static int out(void)          /* the program wrote to the mailbox: 1 = decoding starts, 2 = a picture is ready, 3 = end, 4 = error */
{
    u32 *m = (u32 *)(M + MBOX - BASE); int j, y, bad = 0; static u8 l[4096];
    if (m[0] == 1) { c0 = cyc; return 0; }
    if (m[0] == 4) { printf("  the decoder reports error 0x%x\n", m[1]); wrong++; return 0; }
    if (m[0] == 3) return 1;
    { u64 t = cyc - c0; if (t < cmin) cmin = t; if (t > cmax) cmax = t; printf("  picture %d: %.2f million clocks\n", pics + 1, t / 1e6); fflush(stdout); }
    for (j = 0; j < 3; j++) for (y = 0; y < (int)(j ? m[5] / 2 : m[5]); y++) { int w = j ? m[4] / 2 : m[4]; if (fread(l, 1, w, ref) != (size_t)w || memcmp(l, mem(m[1 + j] + y * (j ? m[7] : m[6]), 0), w)) bad = 1; }
    if (bad && !wrong++) printf("  first wrong picture: %d\n", pics + 1);
    return ++pics >= maxp;
}
#ifndef C64_PART
int main(int c, char **v)
{
    FILE *s; int n, e, lf = -1, tr = getenv("TRACE") != 0; u32 pc; int fast[64]; u64 packets = 0; ins *k;
    if (c < 4) return 1;
    M = calloc(1, SIZE); load(v[1]); s = fopen(v[2], "rb"); ref = fopen(v[3], "rb"); if (!s || !ref) { printf("no films\n"); return 1; }
    n = fread(M + STREAM + 4 - BASE, 1, 0x1f00000, s); memcpy(M + STREAM - BASE, &n, 4); maxp = c > 4 ? atoi(v[4]) : 1000; usecache = c > 5;
    static struct { u64 n, b, c; } WHO[2][8000]; int wc = -1, ws = -1; for (n = 0; n < NF; n++) { if (!strcmp(FN[n], "memcpy")) wc = n; if (!strcmp(FN[n], "memset")) ws = n; }
    for (n = 0; n < NF && strcmp(FN[n], "c_int00"); n++) ; if (n == NF) { printf("no start\n"); return 1; }
    pc = FA[n]; C[1] = 0x0c010100; (void)fast; (void)brt; (void)brto; (void)packets;
    for (;; cyc++) {
        int w = cyc & 7, st = 0, r;
        for (n = 0; n < WN[w]; n++) R[W[w][n].r] = W[w][n].v; WN[w] = 0;
        if (bo != bi && BQ[bo % 8].t == cyc) { pc = BQ[bo++ % 8].to; nops = 0; }
        else if (nops > 0) { nops--; FC[k->fn]++; continue; }
        pcs = pc; if (pc - BASE >= SIZE || (e = at[(pc - BASE) / 4]) < 0) die("jumped to something that is not code", 0);
        if (tr && (I[e].fn != lf)) printf("%llu %s %08x A4=%x B4=%x A6=%x SP=%x\n", (unsigned long long)cyc, FN[lf = I[e].fn], pc, R[4], R[36], R[6], R[47]);
        k = &I[e]; if (usecache) st += l1pget(pc);
        do { r = run1(&I[e]); if (r < 0) goto end; st += r > 1 ? r : 0; if (r == 1) st |= 1; pc += 4; e++; } while (e < NI && I[e].par && I[e].at == pc);
        for (n = 0, w = (cyc + 1) & 7; n < WN[w]; n++) lastw[W[w][n].r] = cyc + 1;
        FC[k->fn] += 1 + st; FS[k->fn] += st; total_stall += st;
        if (k->fn == wc || k->fn == ws) {          /* who asks for all that copying and clearing? */
            static int in = -1; int f = k->fn == ws;
            if (k->at == FA[k->fn]) { u32 ra = R[35]; int x = ra - BASE < SIZE ? at[(ra - BASE) / 4] : -1; in = x < 0 ? -1 : I[x].fn; if (in >= 0) { WHO[f][in].n++; WHO[f][in].b += R[6]; } }
            if (in >= 0) WHO[f][in].c += 1 + st;
        }
    }
end:
    printf("  %d pictures, %d wrong. Clocks without waits %.1f M, waits %.1f M\n", pics, wrong, cyc / 1e6, total_stall / 1e6);
    if (usecache) printf("  misses: code %.2f M, data %.2f M, of these to SDRAM %.2f M, written back %.2f M\n", mP / 1e6, mD / 1e6, m2 / 1e6, mW / 1e6);
    { u64 all = 0, big; int j, b; for (j = 0; j < NF; j++) all += FC[j]; for (n = 0; n < 24; n++) { big = 0; b = 0; for (j = 0; j < NF; j++) if (FC[j] > big) { big = FC[j]; b = j; } if (!big) break; printf("  %5.1f %%  %7.2f M per picture, %5.2f of it waiting  %s\n", 100.0 * big / all, pics ? big / 1e6 / pics : 0, pics ? FS[b] / 1e6 / pics : 0, FN[b]); FC[b] = 0; } }
    for (n = 0; n < 2; n++) { int k, j, b; for (k = 0; k < 8; k++) { u64 big = 0; for (j = 0; j < NF; j++) if (WHO[n][j].c > big) big = WHO[n][b = j].c; if (big < 100000) break; printf("    %s for %s: %.2f M, %.0f times, %.1f KB a picture\n", n ? "memset" : "memcpy", FN[b], big / 1e6 / pics, (double)WHO[n][b].n / pics, WHO[n][b].b / 1024.0 / pics); WHO[n][b].c = 0; } }
    if (getenv("MISSES")) for (n = 0; n < SIZE >> 12; n++) if (mReg[n][0] + mReg[n][1] > 100u * pics) printf("    %08x read %6.0f write %6.0f lines a picture\n", BASE + (n << 12), (double)mReg[n][0] / pics, (double)mReg[n][1] / pics);
    printf("  memory on the chip: %.1f MB\n", *(u32 *)(M + 0x7ff0020) / 1048576.0);
    printf("RESULT: %s\n", pics && !wrong ? "PASS (chip code decodes the same pictures as FFmpeg)" : "FAIL"); return !(pics && !wrong);
}
#endif
