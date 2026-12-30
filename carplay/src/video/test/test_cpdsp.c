/* The loader against a pretend chip: right order, nothing changed when something is not as expected. */
#define VC_PLAN_ONLY
#include "../cpdsp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char *M; static int writes, bad; static unsigned stuck;
static unsigned rd(void *u, unsigned a) { unsigned v; (void)u; memcpy(&v, M + a - 0x80000000U, 4); return v; }
static void wr(void *u, unsigned a, unsigned v) { (void)u; writes++; if (a != stuck) memcpy(M + a - 0x80000000U, &v, 4); }
static const vc_mem m = { rd, wr, 0 };
static void ok(int c, const char *t) { printf("  %s %s\n", c ? "ok   " : "WRONG", t); bad += !c; }
static void fresh(void) { memset(M, 0, 0x2000000); wr(0, 0x808619e8, 0x0272802a); wr(0, 0x808619ec, 0x02404eea); wr(0, 0x80861e1c, 0x005b8091); wr(0, 0x8086208c, 0x005bca91);
    wr(0, 0x80a5d214, 0x80400000); wr(0, 0x80400030, 0x81470000); wr(0, 0x81470004, 0xb90000); writes = 0; stuck = 0; }
static int audis(void) { return rd(0, 0x808619e8) == 0x0272802a && rd(0, 0x808619ec) == 0x02404eea && rd(0, 0x80861e1c) == 0x005b8091 && rd(0, 0x8086208c) == 0x005bca91; }
int main(int c, char **v)
{
    static unsigned char f[0x100000]; unsigned n; struct cpd_stat s; FILE *h = c > 1 ? fopen(v[1], "rb") : 0; if (!h) { printf("no cpdsp.bin: run src/dsp/link-hook.sh first\n"); return 1; }
    n = fread(f, 1, sizeof f, h); fclose(h); M = malloc(0x2000000);
    fresh(); ok(!cpd_load(&m, f, n), "loads"); ok(!memcmp(M + 0x1470080, f + 24, n - 24), "whole block in place"); ok(rd(0, 0x81470004) == 0xb90000, "the memory manager's note untouched"); ok(!audis(), "switched on");
    ok(!cpd_status(&m, f, &s) && !s.pictures, "status readable");
    M[0x1470080 + 0x7a000] ^= 1; writes = 0; ok(!cpd_load(&m, f, n) && writes == 4, "second time: block not written again");
    ok(!cpd_off(&m) && audis(), "off: Audi's words back"); wr(0, 0x80400030, 0x814f0000); writes = 0; ok(!cpd_load(&m, f, n) && writes == 4 && !audis(), "on again after its place was reserved");
    fresh(); wr(0, 0x80861e1c, 5); writes = 0; ok(cpd_load(&m, f, n) == 2 && !writes, "unknown program: nothing written");
    fresh(); wr(0, 0x81470004, 0x300000); writes = 0; ok(cpd_load(&m, f, n) == 3 && !writes, "memory in use: nothing written");
    fresh(); wr(0, 0x80400030, 0x81500000); writes = 0; ok(cpd_load(&m, f, n) == 3 && !writes, "place in use: nothing written");
    fresh(); wr(0, 0x80400030, 0x814f0000); wr(0, 0x814f0004, 0xb10000); wr(0, 0x81470080, 77); ok(!cpd_load(&m, f, n) && !memcmp(M + 0x1470080, f + 24, n - 24) && !audis(), "an earlier version of ours is replaced");
    fresh(); wr(0, 0x80400030, 0x814f0000); wr(0, 0x814f0004, 0x300000); writes = 0; ok(cpd_load(&m, f, n) == 3 && !writes, "but not while memory is in use");
    fresh(); f[5000] ^= 1; ok(cpd_load(&m, f, n) == 1 && !writes, "damaged file: nothing written"); f[5000] ^= 1; ok(cpd_load(&m, f, n - 4) == 1 && !writes, "short file: nothing written");
    fresh(); stuck = 0x81480000; ok(cpd_load(&m, f, n) == 4 && audis(), "block not taken: not switched on"); fresh(); stuck = 0x80861e1c; ok(cpd_load(&m, f, n) == 5 && audis(), "word not taken: all put back");
    printf("RESULT: %s\n", bad ? "FAIL" : "PASS"); return bad;
}
