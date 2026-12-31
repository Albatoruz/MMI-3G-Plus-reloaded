/* Audi's own H.264 part, from the firmware on this PC, calls our decoder in the simulator: open, every picture, close.
 * Its real memory manager is used too. Only what needs the running system (waiting, the picture queue) is replaced here. Own code; Audi's program
 * is read from the private work folder and never shared.   audi_link AUDI.dis HOOK.dis CPDS.bin FILM.h264 FILM.yuv PICTURES */
#define C64_PART
#include "c64sim.c"
#define RET 0x87fffff0u
#define OBJ 0x87000000u
#define FRAME 0x87002000u
#define PIC 0x80b80000u        /* Audi's picture pool */
static u64 flushwait; static u8 low[0x40000], regs[0x20] __attribute__((aligned(4))); static u32 tim[4]; static u32 nxt[10], hi[10]; static u32 mar; static int allflush; static int allocs, frees, npic, flushed;
#define WD(a) (*(u32 *)(M + (a) - BASE))
static u8 *oth(u32 a)
{
    if (a < sizeof low - 8) return low + a;
    if (a >> 8 == 0x018440) {
        u32 *g = (u32 *)regs;
        if ((a & 0xff) >= 0x20 && (a & 0xff) < 0x38) {      /* the small caches for a range: {start, words}; done at once here. Code goes, too */
            static u32 x[2]; if (a & 4 && x[1]) { int i, j; for (i = 0; i < 512; i++) if (l1p[i] << 5 < 0x40000) l1p[i] = 0xffffffff; for (i = 0; i < 128; i++) for (j = 0; j < 2; j++) if (l1d[i][j] << 6 < 0x40000) l1d[i][j] = 0; x[1] = 0; } return (u8 *)&x[a >> 2 & 1]; }
        if ((a & 0xff) == 0x14) { if (g[1]) { u32 t, e = (g[0] + g[1] * 4 + 127) >> 7; for (t = g[0] >> 7; t < e; t++) { int i; for (i = 0; i < 4; i++) if (l2[t % L2SETS][i] == t) { if (l2d[t % L2SETS][i]) flushwait += L2BACK; l2[t % L2SETS][i] = 0; l2d[t % L2SETS][i] = 0; } flushwait += 4; }
            for (t = g[0] >> 6; t < e * 2; t++) { int i; for (i = 0; i < 2; i++) if (l1d[t & 127][i] == t) l1d[t & 127][i] = 0; } g[1] = 0; flushed++; } return regs + 4; }
        return regs;
    }
    if (a == 0x01848204) return (u8 *)&mar;
    if (a == 0x01840000) { static u32 z = 3; return (u8 *)&z; }
    if (a == 0x01845004) { static u32 z; z = 0; allflush++; return (u8 *)&z; }
    if (a >> 4 == 0x01ac000) { if (tim[0] & 0x80) tim[2] = (u32)((cyc + total_stall + flushwait) / 8); return (u8 *)tim + (a & 15); }
    return 0;
}
static const u32 pool[10][2] = { { 0x80400000, 0x40000 }, { 0x8080, 0x16900 }, { 0x80, 0x8000 }, { 0x80480000, 0x2ffc00 }, { 0x80b80000, 0x4bfc00 }, { 0x81040000, 0x42fc00 }, { 0x81470000, 0xb90000 }, { 0x80020000, 0x8000 }, { 0x80100000, 0x2ffc00 } };
static int skipped; static int memmem_(const u8 *p, int n) { int i; for (i = 0; i + 7 < n; i++) if (!memcmp(p + i, "\x3e" "CPagain", 8)) return 1; return 0; }
static int p0; static u32 want; static void ok(int c, const char *w) { if (!c) { printf("  WRONG: %s\n", w); wrong++; } }
static int stub(u32 pc)        /* 1 = this place is ours */
{
    switch (pc) {
    case 0x80a0c700: printf("  Audi's memory manager complains: %s\n", R[4] >= BASE ? (char *)M + R[4] - BASE : "?"); wrong++; R[4] = 0; return 1;
    case 0x8088aaf8: R[4] = 0; return 1;                                /* reads the stream's description, filled in below */
    case 0x8085fd3c: R[4] = 0; return 1;                                /* picture output start */
    case 0x808a2580: R[4] = 0; return 1;                                /* a division for the clock */
    case 0x80829b18: WD(R[38]) = want; WD(R[6]) = 0; R[4] = 0; return 1;      /* the picture's time */
    case 0x80882538: case 0x808826fc: case 0x808622d4: case 0x80a0ca60: case 0x80a0c640: R[4] = 0; return 1;
    case 0x80847210: case 0x808473a0: case 0x808481b0: case 0x80860584: R[4] = 0; return 1;
    case 0x808611f8: WD(R[36]) = FRAME; WD(FRAME + 13 * 4) = PIC + (npic & 1) * 0xc0000; WD(FRAME + 14 * 4) = WD(FRAME + 13 * 4) + 384000; WD(FRAME + 15 * 4) = WD(FRAME + 13 * 4) + 576000; R[4] = 0; return 1;
    case 0x808614f0: { static u8 r[576000]; u32 f = R[36], y; int j, bad = 0;      /* a finished picture goes to the screen */
        if (fread(r, 1, sizeof r, ref) != sizeof r) die("no reference picture", 0);
        if (memcmp(M + WD(f + 52) - BASE, r, 384000)) bad = 1;
        for (j = 0; j < 2; j++) for (y = 0; y < 480; y++) if (memcmp(M + WD(f + 56 + 4 * j) - BASE + y * 400, r + 384000 + j * 96000 + (y / 2) * 400, 400)) bad = 1;
        if (WD(f + 16) != want) { printf("  picture %d has number %u, not %u\n", npic + 1, WD(f + 16), want); bad = 1; }
        if (bad) printf("  picture %d is wrong\n", npic + 1);
        wrong += bad; npic++; R[4] = 0; return 1; }
    }
    return 0;
}
static u32 XN[20000], XF[20000]; static int at_start(u32 pc) { return FA[I[CODEAT(pc)].fn] == pc; }
static u32 call(u32 pc, u32 a, u32 b)
{
    int e, n, kf = -1; ins *k; R[4] = a; R[36] = b; R[35] = RET; R[47] = 0x87f00000; R[46] = 0x80a5d060; bi = bo = 0; nops = 0;
    for (;; cyc++) {
        u64 ts; int w = cyc & 7, r; for (n = 0; n < WN[w]; n++) R[W[w][n].r] = W[w][n].v; WN[w] = 0;
        if (bo != bi && BQ[bo % 8].t == cyc) { pc = BQ[bo++ % 8].to; nops = 0; } else if (nops > 0) { nops--; if (kf >= 0) FC[kf]++; continue; }
        if (pc == RET) return R[4];
        if (stub(pc)) { for (n = 0; n < 8; n++) WN[n] = 0; pc = R[35]; bi = bo; continue; }
        pcs = pc; if ((e = CODEAT(pc)) < 0) die("jumped to something that is not code", 0);
        if (pc < 0x40000 && *(u32 *)oth(pc) != lww[pc / 4]) die("this code is not on the chip (any more)", 0);
        { static int side, from; if (kf >= 0) from = kf; if ((pc < 0x40000) != side && at_start(pc)) { XN[I[e].fn]++; XF[I[e].fn] = from; } side = pc < 0x40000; }      /* calls between the fast and the big memory */
        k = &I[e]; kf = k->fn; ts = total_stall; if (usecache) total_stall += l1pget(pc);
        do { r = run1(&I[e]); if (r < 0) return 0; if (usecache) total_stall += r; pc += 4; e++; } while (e < NI && I[e].par && I[e].at == pc);
        FC[kf] += 1 + total_stall - ts; FS[kf] += total_stall - ts;
        for (n = 0, w = (cyc + 1) & 7; n < WN[w]; n++) lastw[W[w][n].r] = cyc + 1;
    }
}
static void change(u32 at_, u32 was, u32 now) { ins *x = &I[at[(at_ - BASE) / 4]]; ok(WD(at_) == was, "a word of Audi's program is not what we expect"); WD(at_) = now;
    if (now == 1) { u8 p = x->par; memset(x, 0, sizeof *x); x->at = at_; x->op = O_NOP; x->par = p; } else x->o[0].v = x->op == O_MVKH ? (now >> 7 & 0xffff) << 16 : (s32)(s16)(now >> 7); }
int main(int c, char **v)
{
    static u8 s[1 << 25]; FILE *f; int n, i, a = 0, slice = 0, want_n; u32 h[6], t; u64 t0;
    if (c < 7) return 1;
    want_n = atoi(v[6]); fastset(); usecache = 1; M = calloc(1, SIZE); other = oth; load(v[1]); load(v[2]);
    f = fopen(v[3], "rb"); fread(h, 4, 6, f); fread(M + h[1] - BASE, 1, h[2], f); fclose(f);
    f = fopen(v[4], "rb"); n = fread(s, 1, sizeof s, f); fclose(f); ref = fopen(v[5], "rb");
    /* Audi's real memory manager, as its start-up leaves it; "tight": other programs already hold 1.5 MB of our pool */
    WD(0x80a5d20c) = 9; WD(0x80a5d210) = 0x80a5d22c; WD(0x80a5d214) = 0x80400000; WD(0x80a5d218) = WD(0x80a5d21c) = WD(0x80a5d220) = 0x80a0c980;
    for (i = 0; i < 9; i++) { u32 b = pool[i][0] + (i ? 0 : 0x100), z = pool[i][1] - (i ? 0 : 0x100); WD(0x80a5d22c + 12 * i) = pool[i][0]; WD(0x80a5d230 + 12 * i) = pool[i][1]; WD(0x80400000 + 8 * i) = b;
        if (i == 6 && c > 7) z -= 0x180000; if (b >= BASE) { WD(b) = 0; WD(b + 4) = z; } else { *(u32 *)oth(b) = 0; *(u32 *)oth(b + 4) = z; } }
    for (i = 0; i < 9; i++) WD(0x80a5d298 + 4 * i) = i;                 /* the pools' numbers, given at the chip's start */
    t = h[3]; change(0x808619e8, 0x0272802a, 0x0200002a | (t & 0xffff) << 7); change(0x808619ec, 0x02404eea, 0x0200006a | (t >> 16) << 7);
    change(0x80861e1c, 0x005b8091, 1); change(0x8086208c, 0x005bca91, 1);
    WD(OBJ + 37 * 4) = OBJ + 0x1800; WD(OBJ + 0x1800) = 800; WD(OBJ + 0x1804) = 480; WD(OBJ + 0x1808) = 30000;
    printf("== opening\n"); t = call(0x808619c8, OBJ, OBJ); ok(t == 0, "opening failed"); t = WD(OBJ + 0xae * 4); ok(t && WD(t) == h[3], "Audi's program does not use our table");
    *(u16 *)(M + OBJ + 416 - BASE) = 0; WD(OBJ + 0x106 * 4) = 1; t0 = cyc + total_stall + flushwait;      /* set by the part that starts the player; first one: 1 = empty the decoder first */
    for (i = 0; i <= n && npic < want_n && wrong < 5; i++) {
        int st = i + 3 < n && !s[i] && !s[i + 1] && s[i + 2] == 1, ty = st ? s[i + 3] & 31 : 0;
        if (i == n || (st && slice && (ty != 1 && ty != 5 ? 1 : s[i + 4] & 0x80))) {
            int was = npic; int len = n - a > 123496 ? 123496 : n - a; memcpy(M + 0x86000000 - BASE, s + a, len); want = 1000 + npic;
            WD(OBJ + 0x2a * 4) = 0x86000000; WD(OBJ + 0x2e * 4) = len;
            if (getenv("PROF") && npic == atoi(getenv("PROF"))) { memset(FC, 0, NF * 8); memset(FS, 0, NF * 8); memset(XN, 0, sizeof XN); mP = mD = m2 = mW = 0; memset(mReg, 0, sizeof mReg); p0 = npic; }
            WD(0x808f4580) = 0x24; WD(0x808f4540 + 8) = WD(0x808f4540 + 20) = WD(0x808f4540 + 12) = 0;      /* Audi's watchdog has just looked; tasks 2 and 5 work */
            u64 q = cyc + total_stall + flushwait, qf = flushwait; call(0x8086232c, OBJ, OBJ + 0x1900); ok(WD(0x808f4540 + 8) && WD(0x808f4540 + 20) && !WD(0x808f4540 + 12), "the watchdog would take the chip for crashed"); if (getenv("PROF")) printf("  picture %d: %.2f M clocks, %.2f of it the cache going back\n", npic, (cyc + total_stall + flushwait - q) / 1e6, (flushwait - qf) / 1e6); if (npic == was && was && memmem_(s + a, i - a)) { npic++; skipped++; fseek(ref, 576000L * npic, SEEK_SET); }      /* nothing new: the screen keeps the last picture */
            if (npic != was + 1) { ok(0, "no picture came out"); npic = was + 1; fseek(ref, 576000L * npic, SEEK_SET); }
            { int u = WD(OBJ + 0x1900); if (u != i - a && u != i - a - 1) { printf("  used %d of a picture of %d\n", u, i - a); wrong++; } }      /* a zero before the start code may go either way */
            a = i; slice = 0;
        }
        if (st) { if (ty == 1 || ty == 5 || (s[i + 3] == 0x3e && s[i + 4] == 'C')) slice = 1; i += 2; }
    }
    if (getenv("PROF")) { int j, b = 0, np = npic - p0; if (getenv("ALL")) { FILE *q = fopen(getenv("ALL"), "w"); for (j = 0; j < NF; j++) if (FC[j]) fprintf(q, "%.0f %.0f %08x %s\n", (double)FC[j] / np, (double)FS[j] / np, FA[j], FN[j]); fclose(q); } if (getenv("CROSS")) for (n = 0; n < 24; n++) { for (j = 0; j < NF; j++) if (XN[j] > XN[b]) b = j; if (!XN[b]) break; printf("  cross %6u to %s, last from %s\n", XN[b] / np, FN[b], FN[XF[b]]); XN[b] = 0; } b = 0; printf("  a picture: code misses %.0f, data %.0f, to SDRAM %.0f, back %.0f\n", (double)mP / np, (double)mD / np, (double)m2 / np, (double)mW / np);
        for (n = 0; n < 32; n++) { u64 big = 0; for (j = 0; j < NF; j++) if (FC[j] > big) big = FC[b = j]; if (!big) break; printf("  %7.2f M a picture, %5.2f waiting  %s\n", big / 1e6 / np, FS[b] / 1e6 / np, FN[b]); FC[b] = 0; }
        for (n = 0; n < SIZE >> 12; n++) if (mReg[n][0] + mReg[n][1] > 40u * np) printf("    %08x read %6.0f write %6.0f lines a picture\n", BASE + (n << 12), (double)mReg[n][0] / np, (double)mReg[n][1] / np); }
    t = h[4]; printf("  status: %u calls, %u pictures, %u errors, most %.1f M clocks, %.1f MB\n", WD(t + 8), WD(t + 12), WD(t + 16), WD(t + 28) / 1e6, WD(t + 32) / 1048576.0); ok(WD(t + 12) + skipped == (u32)npic, "status counts wrong"); ok(flushed > npic, "cache not written back");
    printf("  bench"); for (i = 0; i < 8; i++) printf(" %u", WD(t + 64 + 4 * i)); printf("\n");
    printf("  %.1f M clocks a picture\n", (cyc + total_stall + flushwait - t0) / 1e6 / npic);
    ok(mar == 1, "our memory is not cached"); printf("== emptying\n"); *(u16 *)(M + OBJ + 416 - BASE) = 1; i = npic; call(0x8086232c, OBJ, OBJ + 0x1900); ok(npic == i && !*(u16 *)(M + OBJ + 416 - BASE), "emptying");
    printf("== closing\n"); t = call(0x80861fbc, OBJ, 0); ok(t == 0, "closing"); ok(mar == 0 && allflush, "cache not as Audi had it");
    { u32 p = WD(0x80400000 + 48), z = 0; for (i = 0; p && i < 99; p = WD(p), i++) z += WD(p + 4); printf("  pool: %d free pieces, %.2f MB, first at %08x\n", i, z / 1048576.0, WD(0x80400000 + 48));
      ok(z == 0xb90000 - 0x80000 - (c > 7 ? 0x180000 : 0) && i == 1 && WD(0x80400000 + 48) == 0x814f0000, "memory not given back"); }
    ok(*(u32 *)oth(0x8080) == 0 && *(u32 *)oth(0x8084) == 0x16900 && WD(0x80400008) == 0x8080, "the memory on the chip was not given back");
    t = call(0x808619c8, OBJ, OBJ); ok(t == 0 && WD(WD(OBJ + 0xae * 4)) == h[3], "opening a second time"); ok(call(0x80861fbc, OBJ, 0) == 0, "closing a second time");
    { static u8 im[0x80000]; int d = 0; f = fopen(v[3], "rb"); fseek(f, 24, SEEK_SET); fread(im, 1, h[2], f); fclose(f); for (i = 0; i < 0x60000; i++) d += im[i] != M[h[1] - BASE + i]; ok(!d, "our program was written over"); }
    printf("RESULT: %s (%d pictures through Audi's own code)\n", !wrong && npic ? "PASS" : "FAIL", npic); return wrong || !npic;
}
