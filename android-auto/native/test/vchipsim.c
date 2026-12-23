/* PC test of vchip.c with the real firmware file: vchipsim NvDspCodecs.elf */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../vchip.h"
static unsigned char *f, *orig; static long fn; static unsigned so, se; static int writes, fail; static unsigned stuck;
static unsigned g4(long o) { unsigned v; memcpy(&v, f + o, 4); return v; }
static unsigned char tab[160];                                   /* the NTSC table, copied at the DSP's start */
static unsigned char *at(unsigned a)
{
    unsigned o = so;
    if (a >= 0x808f3bb0U && a < 0x808f3bb0U + 152) return tab + (a - 0x808f3bb0U);
    while (o + 8 <= se) { unsigned b = g4(o), n = g4(o + 4); if (a >= b && a + 4 <= b + n) return f + o + 8 + (a - b); o += 8 + n; }
    printf("address %x not in the firmware\n", a); exit(1);
}
static unsigned rd(void *u, unsigned a) { unsigned v; (void)u; memcpy(&v, at(a), 4); return v; }
static void wr(void *u, unsigned a, unsigned v) { (void)u; writes++; if (a != stuck) memcpy(at(a), &v, 4); }
#define CK(c, t) do { int ok_ = (c); printf("%-62s %s\n", t, ok_ ? "ok" : "FAILED"); if (!ok_) fail = 1; } while (0)
int main(int c, char **v)
{
    FILE *h = c > 1 ? fopen(v[1], "rb") : 0; vc_mem m = { rd, wr, 0 }; int i, sh, n; unsigned char otab[160];
    unsigned char mem[4096]; unsigned out[VC_REC_MAX], r[6] = { 720, 488, 720, 488, 0x4c0000, 0xc00 };
    if (!h) return 2;
    fseek(h, 0, SEEK_END); fn = ftell(h); rewind(h); f = malloc(fn); orig = malloc(fn);
    if (fread(f, 1, fn, h) != (size_t)fn) return 2;
    sh = (int)g4(32); n = f[48] | f[49] << 8;
    { unsigned st = g4(sh + 40 * (f[50] | f[51] << 8) + 16);
      for (i = 0; i < n; i++) if (!strcmp((char *)f + st + g4(sh + 40 * i), ".nvidia.dspcode")) { so = g4(sh + 40 * i + 16); se = so + g4(sh + 40 * i + 20); } }
    for (i = 0; i < 152; i += 4) memcpy(tab + i, at(0x8096f908U + i), 4);
    memcpy(orig, f, fn); memcpy(otab, tab, 160);
    CK(vc_state(&m) == 0, "all 19 places hold the expected original values");
    CK(vc_apply(&m, 1) == 0 && vc_state(&m) == 1, "switched to 800");
    { int d = 0; for (i = 0; i < fn; i++) d += f[i] != orig[i]; CK(d > 0 && d <= 24, "only the planned program words differ"); }
    CK(vc_apply(&m, 1) == 0 && vc_state(&m) == 1, "switching on twice is harmless");
    CK(vc_apply(&m, 0) == 0 && !memcmp(f, orig, fn) && !memcmp(tab, otab, 160), "switched back: memory identical to the original");
    for (i = 0; i < VC_WORDS; i++) {                             /* any one foreign word: refuse and touch nothing */
        unsigned x = 0x12345678; writes = 0; memcpy(at(vc_dsp[i].addr), &x, 4);
        if (vc_apply(&m, 1) != i + 1 || writes) { printf("foreign word %d not refused\n", i); fail = 1; }
        x = vc_dsp[i].old_v; memcpy(at(vc_dsp[i].addr), &x, 4);
    }
    CK(!memcmp(f, orig, fn), "each of 19 foreign values refused, nothing written");
    stuck = vc_dsp[7].addr; CK(vc_apply(&m, 1) == -1 && vc_state(&m) == 2, "a word that does not take the value is noticed");
    stuck = 0; CK(vc_apply(&m, 0) == 0 && !memcmp(f, orig, fn) && !memcmp(tab, otab, 160), "a half-done change is put back completely");
    memset(mem, 0, sizeof mem);
    for (i = 0; i < 6; i++) { r[4] += 0x100000; memcpy(mem + 0x184 + i * VC_REC_STEP, r, sizeof r); }
    r[5] = 0x700; memcpy(mem + 0x800, r, sizeof r); r[5] = 0xc00; r[2] = 640; memcpy(mem + 0x900, r, sizeof r);
    CK(vc_find_records(mem, sizeof mem, 0x1000, out, VC_REC_MAX) == 6 && out[0] == 0x1184 && out[5] == 0x1184 + 5 * VC_REC_STEP, "capture records found, look-alikes ignored");
    puts(fail ? "FAILED" : "all ok"); return fail;
}
