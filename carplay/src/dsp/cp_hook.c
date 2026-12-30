#include "cp_hook.h"
#include "cp_avc.h"
#include "cp_dress.h"
#include <string.h>
#define W 800
#define H 480
#define STACK 0x10000
struct obj { const void *fxns; struct cp_avc *dec; unsigned char *arena, *last[3]; };
volatile struct cp_hook_stat cp_hook_stat = { 0x43504156 };
int cp_on_stack(int (*fn)(void *), void *arg, void *top);      /* cp_hook_asm.asm: Audi's task has only a few KB of stack */
/* timer 2 of the DM642 (TI SPRU580), which Audi's program leaves alone: counts every 8th clock */
#define T2 ((volatile unsigned *)0x01ac0000)
static unsigned clocks(void) { return T2[2] * 8; }
static void clocks_on(void) { if (!(T2[0] & 0x80)) { T2[1] = 0xffffffffu; T2[0] = 0x2c0; } }

/* --- the chip's cache: Audi moves video in and pictures out behind the processor's back (TI SPRU656, L2WIBAR/L2WIWC) --- */
static void cache(const void *p, unsigned n)
{
    unsigned a = (unsigned)p & ~127u; n = (n + ((unsigned)p - a) + 127) & ~127u;
    while (n) { unsigned k = n > 0x20000 ? 0x20000 : n; *(volatile unsigned *)0x01844010 = a; *(volatile unsigned *)0x01844014 = k >> 2; while (*(volatile unsigned *)0x01844014) ; a += k; n -= k; }
}

/* Audi's start code lets the processor cache only the first 16 MB (0x80xxxxxx). Our program and memory are in the second: seen in the
 * car, 33 times slower. MAR129 (TI SPRU656) switches caching for 0x81xxxxxx; on while our decoder is open, then as it was. */
#define MAR129 (*(volatile unsigned *)0x01848204)
#define L2WBINV (*(volatile unsigned *)0x01845004)
static unsigned mar_was;
static void fast(int on)
{
    unsigned was;
    if (on) { mar_was = MAR129 & 1; MAR129 = 1; (void)MAR129; cp_hook_stat.cached = MAR129 & 1; }
    else if (!mar_was) { was = _disable_interrupts(); L2WBINV = 1; while (L2WBINV & 1) ; MAR129 = 0; (void)MAR129; _restore_interrupts(was); }
}
#define TOO_SLOW 400000000u   /* clocks: a picture that takes this long would keep the chip from its other work */

/* --- memory: everything our decoder asks for comes from the one block Audi's framework gave us --- */
struct blk { unsigned n; struct blk *next; };                  /* free list, sorted by address; 8 bytes in front of every block */
static struct blk *freelist; static unsigned inuse;
static void arena_init(unsigned char *p, unsigned n) { freelist = (struct blk *)p; freelist->n = n & ~7u; freelist->next = 0; inuse = 0; }
void *malloc(unsigned n)
{
    struct blk **pp = &freelist, *b; n = (n + 15) & ~7u;
    while ((b = *pp) && b->n < n) pp = &b->next;
    if (!b) return 0;
    if (b->n >= n + 64) { struct blk *r = (struct blk *)((char *)b + n); r->n = b->n - n; r->next = b->next; *pp = r; b->n = n; } else *pp = b->next;
    inuse += b->n; if (inuse > cp_hook_stat.memory) cp_hook_stat.memory = inuse;
    return b + 1;
}
void free(void *p)
{
    struct blk *b = (struct blk *)p - 1, *a = 0, *c = freelist; if (!p) return;
    inuse -= b->n; while (c && c < b) { a = c; c = c->next; }
    b->next = c; if (c && (char *)b + b->n == (char *)c) { b->n += c->n; b->next = c->next; }
    if (!a) freelist = b; else { a->next = b; if ((char *)a + a->n == (char *)b) { a->n += b->n; a->next = b->next; } }
}
void *calloc(unsigned a, unsigned b) { void *p = malloc(a * b); if (p) memset(p, 0, a * b); return p; }

/* --- TI's interface --- */
/* The first thing Audi's program asks us, and it is not holding memory yet: take our program's place out of the list of free
 * memory (TI's DSP/BIOS keeps {next, size} at the start of every free block, and a {first, -} pair for each pool). */
static void keep_place(void)
{
    unsigned *head = *(unsigned **)0x80a5d214 + 2 * 6, *b = (unsigned *)CP_HOOK_POOL, *n = (unsigned *)(CP_HOOK_POOL + CP_HOOK_KEEP), was, k = 0, *p;
    was = _disable_interrupts();
    if (head[0] == CP_HOOK_POOL && b[1] > CP_HOOK_KEEP + 64) { n[0] = b[0]; n[1] = b[1] - CP_HOOK_KEEP; head[0] = (unsigned)n; }
    cp_hook_stat.kept = head[0] >= CP_HOOK_POOL + CP_HOOK_KEEP;
    for (p = (unsigned *)head[0]; p && k < 64; p = (unsigned *)p[0]) if (!k++ || p[1] > cp_hook_stat.pool_free) cp_hook_stat.pool_free = p[1];
    /* the fast memory on the chip, pools 1 and 2: how much is free? Only looked at. */
    for (k = 0; k < 2; k++) { unsigned most = 0, c = 0; for (p = *(unsigned **)(*(unsigned **)0x80a5d214 + 2 * (k + 1)); p && c < 64; p = (unsigned *)p[0], c++) if (p[1] > most) most = p[1]; cp_hook_stat.onchip[k] = most; }
    _restore_interrupts(was);
}
static int h_num(void) { keep_place(); cache((const void *)&cp_hook_stat, sizeof cp_hook_stat); return CP_HOOK_MEMTABS; }
static int h_alloc(const void *params, const void **parent, struct cp_memtab *m)
{
    (void)params; if (parent) *parent = 0;
    m[0].size = sizeof(struct obj); m[1].size = CP_HOOK_ARENA;
    m[0].alignment = m[1].alignment = 128; m[0].space = m[1].space = 17; m[0].attrs = m[1].attrs = 1; m[0].base = m[1].base = 0;   /* external, kept between calls */
    return CP_HOOK_MEMTABS;
}
/* How fast is this chip for us? In 8ths of a clock count (timer 2); the simulator runs the same and gives the reference. */
extern cregister volatile unsigned CSR, IER;
#pragma FUNC_CANNOT_INLINE(spin)
static unsigned spin(unsigned n) { unsigned x = 1; for (; n; n--) x = _rotl(x, 3) ^ n; return x; }
#pragma FUNC_CANNOT_INLINE(rdall)
static unsigned rdall(const volatile unsigned *p, unsigned n) { unsigned x = 0; for (; n; n--) x += *p++; return x; }
#pragma FUNC_CANNOT_INLINE(wrall)
static void wrall(volatile unsigned *p, unsigned n) { for (; n; n--) *p++ = n; }
static volatile unsigned sink;
#define TIME(k, what) { unsigned t = T2[2]; what; cp_hook_stat.bench[k] = T2[2] - t; }
static void bench(unsigned char *m)
{
    unsigned was; volatile unsigned *p = (volatile unsigned *)m;
    cp_hook_stat.ccfg = *(volatile unsigned *)0x01840000; cp_hook_stat.csr = CSR; cp_hook_stat.ier = IER;
    was = _disable_interrupts();
    TIME(0, sink = spin(40000)) TIME(1, sink = spin(40000))              /* the processor alone, cold and warm */
    _restore_interrupts(was); was = _disable_interrupts();
    TIME(2, sink = rdall(p, 16384)) TIME(3, sink = rdall(p, 16384))      /* 64 KB from memory, then again: from the cache if there is one */
    _restore_interrupts(was); was = _disable_interrupts();
    TIME(4, sink = rdall(p, 1024)) TIME(5, sink = rdall(p, 1024))        /* 4 KB: the small, fastest cache */
    TIME(6, wrall(p, 16384))
    _restore_interrupts(was);
    TIME(7, sink = spin(4000000))                                       /* 100 times number 1 if no other task takes the processor */
}

/* Audi's part hands over whatever has arrived, often dozens of pictures, and asks for one picture and how many bytes it took.
 * Length of the first picture with its headers; n if no next one follows (*cut: it may go on). H.264 7.4.1.2.4: a new picture begins
 * with a header after a slice, or with a slice whose first macroblock is 0 (first bit after the NAL byte set). */
static int one_picture(const unsigned char *b, int n, int *cut, int *real)       /* real: without the zeros it is filled up with */
{
    int i = 0, slice = 0, seen = 0, from = 0, to = -99; *cut = 0;
    while (i + 4 < n) {
        if (i + 8 > seen && seen < n) { int k = n - seen > 4096 ? 4096 : n - seen; cache(b + seen, k); seen += k; }      /* only what we look at: the rest can be 1 MB */
        if (b[i + 2] > 1) { i += 3; continue; }
        /* live pictures are filled up with zeros to 80 KB: over them in steps, never past the next start code */
        if (!b[i] && !((unsigned)(b + i) & 7)) { int k = i, e = seen - 16; while (k < e && !_amem8_const(b + k)) k += 8; if (k > i + 8) { if (i > to) from = i; to = k; i = k - 4; continue; } }
        if (b[i] || b[i + 1] || b[i + 2] != 1) { i++; continue; }
        { int t = b[i + 3] & 31, s = t == 1 || t == 5; if (slice && (s ? b[i + 4] & 0x80 : t != 31)) { i -= i > 0 && !b[i - 1]; *real = i - to < 16 ? from : i; return i; } slice |= s || (b[i + 3] == 0x3e && b[i + 4] == 'C'); i += 3; }
    }
    *cut = 1; *real = n - to < 32 ? from : n; return n;
}

extern int cp_c64_twice; void cp_c64_copy8(const unsigned char *s, unsigned char *d, int n);
struct job { struct obj *o; unsigned char *b, **planes; int n, r; };
static int do_open(void *u) { struct job *j = u; j->o->dec = cp_avc_open(W, H); return j->o->dec != 0; }
/* The live film has a fixed number of pictures a second. Where the phone sent none, a marker asks for the last one again (black at the start). */
static int again(struct job *j)
{
    int k; cp_hook_stat.repeats++;
    for (k = 0; k < 3; k++) {
        int n = k ? W * H / 2 : W * H; unsigned char *f = j->o->last[k];
        if (!f) memset(j->planes[k], k ? 128 : 16, n); else if (f != j->planes[k]) { cp_c64_copy8(f, j->planes[k], n); }
        j->o->last[k] = j->planes[k];
    }
    return 1;
}
static int do_decode(void *u)
{
    struct job *j = u; struct cp_avc_pic p; int r;
    if (cp_is_repeat(j->b, j->n)) return again(j);
    cp_undress(j->b, j->n); cp_c64_twice = 1;      /* a colour line for every row */
    cp_avc_target(j->o->dec, j->planes[0], j->planes[1], j->planes[2]);
    r = cp_avc_decode(j->o->dec, j->b, j->n, &p); if (r == 1) { j->o->last[0] = j->planes[0]; j->o->last[1] = j->planes[1]; j->o->last[2] = j->planes[2]; }
    if (r == 1 && (p.w != W || p.h != H || p.y != j->planes[0])) return -1;       /* Audi's pictures are set to this size */
    return r;
}
static int run(struct obj *o, int (*fn)(void *), struct job *j) { j->o = o; return cp_on_stack(fn, j, o->arena + STACK); }
static int h_init(struct obj *o, const struct cp_memtab *m, void *parent, const void *params)
{
    struct job j; (void)parent; (void)params;
    if (!m[1].base || !cp_hook_stat.kept) return -1;
    o->arena = m[1].base; o->dec = 0; o->last[0] = o->last[1] = o->last[2] = 0; arena_init(o->arena + STACK, m[1].size - STACK);
    fast(1); cp_hook_stat.opened++; cp_hook_stat.clocks_most = 0; clocks_on();
    bench(o->arena);
    if (run(o, do_open, &j)) { cache((const void *)&cp_hook_stat, sizeof cp_hook_stat); return 0; }
    fast(0); return -1;
}
static int h_free(struct obj *o, struct cp_memtab *m)
{
    void *a = o->arena; fast(0); h_alloc(0, 0, m); m[0].base = o; m[1].base = a; o->dec = 0;      /* the blocks are all inside the arena */
    return CP_HOOK_MEMTABS;
}
static int h_process(struct obj *o, struct cp_bufs *in, struct cp_bufs *out, struct cp_in *ia, struct cp_out *oa)
{
    struct job j; int r = 0, cut, all = ia->bytes, n = all; unsigned t = clocks();
    memset((char *)oa + 4, 0, sizeof *oa - 4); oa->id = ia->id; oa->used = n;
    cp_hook_stat.calls++;
    if (n <= 0 || !in || !in->bufs || !in->bufs[0] || !out || !out->bufs || !out->bufs[0] || !out->bufs[1] || !out->bufs[2]) { oa->used = 0; return 0; }
    if (cp_hook_stat.clocks_most > TOO_SLOW) return 0;
    cp_hook_stat.stage = 1; cache((const void *)&cp_hook_stat, sizeof cp_hook_stat);
    j.b = in->bufs[0]; j.n = n; j.planes = out->bufs;
    n = one_picture(j.b, all, &cut, &j.n); oa->used = n; cp_hook_stat.cut += cut;
    if (j.n < 5) j.n = n;
    r = run(o, do_decode, &j);
    cache(j.b, n);
    if (r == 1) { cache(out->bufs[0], W * H); cache(out->bufs[1], W * H / 2); cache(out->bufs[2], W * H / 2); oa->pictures = 1; cp_hook_stat.pictures++; }
    if (r < 0) { cp_hook_stat.errors++; cp_hook_stat.last_error = cp_avc_error(o->dec); }
    cp_hook_stat.stage = 2; t = clocks() - t; { unsigned k = (cp_hook_stat.calls - 1) & 7; cp_hook_stat.bytes[k] = all; cp_hook_stat.used[k] = n; cp_hook_stat.took[k] = t; } cp_hook_stat.ksum += t / 1000; cp_hook_stat.clocks_last = t; if (t > cp_hook_stat.clocks_most) cp_hook_stat.clocks_most = t;
    cache((const void *)&cp_hook_stat, sizeof cp_hook_stat);                 /* the head unit reads it from the memory chips */
    return 0;                                                                /* a bad picture is left out, playing goes on */
}
static int h_control(void) { return 0; }
static void h_nothing(void) { }
const void *const cp_hook_table[13] = { cp_hook_table, h_nothing, h_alloc, h_control, h_nothing, h_free, h_init, h_nothing, h_num, h_process, h_control, h_nothing, h_nothing };
