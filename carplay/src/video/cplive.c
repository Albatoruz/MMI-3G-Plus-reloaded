/* The live film for CarPlay: our copy of Android Auto's avilive.c (same functions, avilive.h), changed for iPhone pictures. They are
 * High profile, which only our own decoder on the video chip reads, so nothing is cut out of a picture here (no narrow.c).
 * The header gets a stand-in that Audi's player accepts (dsp/cp_dress.c), and where the phone sent no picture in time a marker tells
 * our decoder to show the last one again. Only the endless MP4 (AVILIVE_MP4R). Pictures are padded to one size, see avilive_sample. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../dsp/cp_dress.h"
#include "avilive.h"

/* MP4: the index is written before the frames exist, so every frame gets the same size and is padded up to it.
 * avilive_sample: seen 54673 bytes in Waze, 82387 to 103283 in an S25 Ultra's key frames. A bigger one is lost and the phone has to start its picture again (grey). */
long avilive_sample = 106496;      /* 104 KB: the iPhone's map sent key pictures of 82 to 93 KB; each one lost meant a frozen picture for up to 2 s (own car, test15) */
#define SAMPLE (a->sample)
#define RING (a->ringn)          /* 13 MB at 80 KB a picture: always the same number of pictures */
#define SAMPLES (1966080000L / SAMPLE)   /* the plain film has to stay below 2 GB (24000 pictures = 13 minutes at 80 KB) */
#define CHUNK 64                 /* MP4R: pictures per index entry, entries per round (34 s), length, room for reading on past the end of the round */
#define ROUND 16
#define SAMPLES_R 648000L
#define LAP ((long)CHUNK * ROUND * SAMPLE)
#define TAIL (SAMPLE * 22 + SAMPLE * 2 / 5)      /* 1792 KB at 80 KB a picture */
#define HOLD (a->lead + 2)      /* the player is this many pictures behind: nothing new goes in. The chip shows 22 to 26 a second, not 30; without this the film ran away and the picture froze (test12) */
#define QMAX 64
#define QDROP 20                /* more waiting frames than this: ask for a key frame and jump to it */
typedef struct { unsigned char *d; int n, key, mark; } au_t;
struct avilive {
    void (*log)(const char *, ...);
    int cw, ch, vw, vh, fps, lead;
    unsigned char ps[512]; int psn, have_sps, have_pps;      /* for the index: stand-in SPS, PPS */
    unsigned char sps[256], pps[256], in[1024]; int spsn, ppsn, inn;       /* as the phone sent them; in front of a key picture: stand-in, real SPS, PPS */
    unsigned char *hdr; int hdrn;
    int fmt; long samples, size, sample, ringn, toobig;
    unsigned char *ring; long long end;     /* produced bytes (virtual file length so far; MP4R: without the index) */
    int round; long long last;             /* MP4R: where the player read last */
    au_t q[QMAX]; int qn;
    long long want_at, seen_at; unsigned long reads, seen; long held;      /* where the player reads, and when we last saw it read */
    int need_key, want_key, playing;
    long long t0, last_want; long frames, real, dropped, errors, catchup;
    int mark_next, mark_state; long long mark_end;   /* the key path log: the followed picture and where it ends in the film */
};
void avilive_mark_next(avilive_t *a) { a->mark_next = 1; a->mark_state = 1; }
int avilive_mark_state(avilive_t *a) { return a->mark_state; }

static void h4(avilive_t *a, const char *s) { memcpy(a->hdr + a->hdrn, s, 4); a->hdrn += 4; }
static void b4(avilive_t *a, unsigned long v) { unsigned char *p = a->hdr + a->hdrn; p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; a->hdrn += 4; }
static void bz(avilive_t *a, int n) { memset(a->hdr + a->hdrn, 0, (size_t)n); a->hdrn += n; }
static int box(avilive_t *a, const char *t) { int at = a->hdrn; b4(a, 0); h4(a, t); return at; }
static void endbox(avilive_t *a, int at) { int e = a->hdrn; a->hdrn = at; b4(a, (unsigned long)(e - at)); a->hdrn = e; }
static void matrix(avilive_t *a) { b4(a, 0x10000); bz(a, 12); b4(a, 0x10000); bz(a, 12); b4(a, 0x40000000UL); }
/* one track, one chunk, constant frame duration and constant frame size: a short index for any length */
static void header_mp4(avilive_t *a)
{
    int moov, trak, mdia, minf, dinf, dref, stbl, x, y, z, i, spsn, ppsn, co, nc, k; unsigned long dur = (unsigned long)a->samples * 1000 / (unsigned long)a->fps;
    unsigned char *p = a->ps;
    for (i = 4; i + 4 < a->psn && !(p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 0 && p[i + 3] == 1); i++) ;
    spsn = i - 4; ppsn = a->psn - i - 4;
    a->hdrn = 0;
    x = box(a, "ftyp"); h4(a, "isom"); b4(a, 0x200); h4(a, "isom"); h4(a, "iso2"); h4(a, "avc1"); h4(a, "mp41"); endbox(a, x);
    moov = box(a, "moov");
    x = box(a, "mvhd"); bz(a, 12); b4(a, 1000); b4(a, dur); b4(a, 0x10000); b4(a, 0x01000000); bz(a, 8); matrix(a); bz(a, 24); b4(a, 2); endbox(a, x);
    trak = box(a, "trak");
    x = box(a, "tkhd"); b4(a, 3); bz(a, 8); b4(a, 1); b4(a, 0); b4(a, dur); bz(a, 16); matrix(a); b4(a, (unsigned long)a->vw << 16); b4(a, (unsigned long)a->vh << 16); endbox(a, x);
    mdia = box(a, "mdia");
    x = box(a, "mdhd"); bz(a, 12); b4(a, (unsigned long)a->fps * 512); b4(a, (unsigned long)a->samples * 512); b4(a, 0x55c40000UL); endbox(a, x);
    x = box(a, "hdlr"); bz(a, 8); h4(a, "vide"); bz(a, 12); h4(a, "Vide"); h4(a, "oHan"); h4(a, "dler"); bz(a, 1); endbox(a, x);
    minf = box(a, "minf");
    x = box(a, "vmhd"); b4(a, 1); bz(a, 8); endbox(a, x);
    dinf = box(a, "dinf"); dref = box(a, "dref"); b4(a, 0); b4(a, 1); x = box(a, "url "); b4(a, 1); endbox(a, x); endbox(a, dref); endbox(a, dinf);
    stbl = box(a, "stbl");
    x = box(a, "stsd"); b4(a, 0); b4(a, 1);
    y = box(a, "avc1"); b4(a, 0); b4(a, 1); bz(a, 16); b4(a, (unsigned long)a->vw << 16 | (unsigned long)a->vh); b4(a, 0x480000); b4(a, 0x480000);
    b4(a, 0); b4(a, 1UL << 16); bz(a, 30); b4(a, 0x0018ffffUL);
    z = box(a, "avcC");
    a->hdr[a->hdrn++] = 1; memcpy(a->hdr + a->hdrn, p + 5, 3); a->hdrn += 3; a->hdr[a->hdrn++] = 0xff; a->hdr[a->hdrn++] = 0xe1;
    a->hdr[a->hdrn++] = (unsigned char)(spsn >> 8); a->hdr[a->hdrn++] = (unsigned char)spsn; memcpy(a->hdr + a->hdrn, p + 4, (size_t)spsn); a->hdrn += spsn;
    a->hdr[a->hdrn++] = 1;
    a->hdr[a->hdrn++] = (unsigned char)(ppsn >> 8); a->hdr[a->hdrn++] = (unsigned char)ppsn; memcpy(a->hdr + a->hdrn, p + spsn + 8, (size_t)ppsn); a->hdrn += ppsn;
    endbox(a, z); endbox(a, y); endbox(a, x);
    x = box(a, "stts"); b4(a, 0); b4(a, 1); b4(a, (unsigned long)a->samples); b4(a, 512); endbox(a, x);
    x = box(a, "stss"); b4(a, 0); b4(a, 1); b4(a, 1); endbox(a, x);
    x = box(a, "stsc"); b4(a, 0); b4(a, 1); b4(a, 1); b4(a, a->round ? CHUNK : (unsigned long)a->samples); b4(a, 1); endbox(a, x);
    x = box(a, "stsz"); b4(a, 0); b4(a, SAMPLE); b4(a, (unsigned long)a->samples); endbox(a, x);
    nc = a->round ? (int)(a->samples / CHUNK) : 1;
    x = box(a, "stco"); b4(a, 0); b4(a, (unsigned long)nc); co = a->hdrn; bz(a, nc * 4); endbox(a, x);
    endbox(a, stbl); endbox(a, minf); endbox(a, mdia); endbox(a, trak); endbox(a, moov);
    b4(a, (a->round ? (unsigned long)(LAP + TAIL) : (unsigned long)a->samples * SAMPLE) + 8); h4(a, "mdat");
    i = a->hdrn; a->hdrn = co; for (k = 0; k < nc; k++) b4(a, (unsigned long)i + (unsigned long)(k % ROUND) * CHUNK * SAMPLE); a->hdrn = i;
    a->size = i + (a->round ? LAP + TAIL : a->samples * SAMPLE);
}
avilive_t *avilive_new(int vw, int vh, int fps, int lead, void (*log)(const char *, ...))
{
    avilive_t *a = (avilive_t *)calloc(1, sizeof *a);
    if (!a) return 0;
    a->vw = vw & ~1; a->vh = vh & ~1; a->cw = (vw + 15) & ~15; a->ch = (vh + 15) & ~15;
    a->fps = fps; a->lead = lead; a->log = log;
    a->sample = avilive_sample < 32768 ? 32768 : avilive_sample > 262144 ? 262144 : avilive_sample;
    a->ringn = (13 * 1024 * 1024L) / 81920 * a->sample;
    a->ring = (unsigned char *)malloc((size_t)RING); a->hdr = (unsigned char *)malloc(1024 + SAMPLES_R / CHUNK * 4);
    if (!a->ring || !a->hdr) { avilive_free(a); return 0; }
    avilive_format(a, AVILIVE_MP4R, 0); a->need_key = 1;
    return a;
}
void avilive_format(avilive_t *a, int fmt, long samples) { (void)fmt; (void)samples; a->round = 1; a->fmt = AVILIVE_MP4; a->samples = SAMPLES_R; }
long avilive_size(avilive_t *a) { return a->size; }
long avilive_too_big(avilive_t *a) { return a->toobig; }
void avilive_free(avilive_t *a)
{
    int i;
    if (!a) return;
    for (i = 0; i < a->qn; i++) free(a->q[i].d);
    free(a->ring); free(a->hdr); free(a);
}
static void qpop(avilive_t *a, int k);
int avilive_ready(avilive_t *a) { return a->have_sps && a->have_pps; }
void avilive_idle(avilive_t *a, int forget)
{
    a->playing = 0; a->want_key = 0; a->need_key = 1; qpop(a, a->qn);
    if (forget) a->have_sps = a->have_pps = a->spsn = a->ppsn = 0;
}
int avilive_waiting(avilive_t *a) { return a->playing ? a->qn : 0; }
int avilive_want_key(avilive_t *a) { int w = a->want_key; a->want_key = 0; return w; }

static void putring(avilive_t *a, const unsigned char *d, long n)
{
    while (n > 0) {
        long o = (long)(a->end % RING), k = RING - o < n ? RING - o : n;
        memcpy(a->ring + o, d, (size_t)k); a->end += k; d += k; n -= k;
    }
}
static void padring(avilive_t *a, int v, long n)
{
    while (n > 0) { long o = (long)(a->end % RING), k = RING - o < n ? RING - o : n; memset(a->ring + o, v, (size_t)k); a->end += k; n -= k; }
}
/* where the next 00 00 01 (or, with two = 1, also 00 00 00) begins from i on; n if there is none. Looks at every third byte only. */
static int next_code(const unsigned char *d, int i, int n, int two)
{
    while (i + 2 < n) {
        unsigned c = d[i + 2];
        if (c > 1) { i += 3; continue; }
        if (!d[i] && !d[i + 1] && (c || two)) return i;
        i++;
    }
    return n;
}
/* MP4 frame: NAL units with their length in front (parameter sets are in the index), filled up to SAMPLE bytes */
static void sample(avilive_t *a, const unsigned char *d, int n)
{
    long left = SAMPLE; int i = 0;
    i = next_code(d, 0, n, 0) + 3;
    while (i < n) {
        int e = i, nx, last; unsigned char h[5]; long len;
        e = next_code(d, e, n, 1); nx = next_code(d, e, n, 0);
        last = nx + 2 >= n; len = e - i;
        if (last && a->fmt == AVILIVE_MP4) len = left - 4;             /* zero bytes after the frame belong to it */
        h[0] = (unsigned char)(len >> 24); h[1] = (unsigned char)(len >> 16); h[2] = (unsigned char)(len >> 8); h[3] = (unsigned char)len;
        putring(a, h, 4); putring(a, d + i, e - i); left -= 4 + (e - i);
        if (last) {
            if (a->fmt == AVILIVE_MP4) padring(a, 0, left);
            else {                                                     /* filler data NAL unit */
                len = left - 4; h[0] = 0; h[1] = (unsigned char)(len >> 16); h[2] = (unsigned char)(len >> 8); h[3] = (unsigned char)len; h[4] = 12;
                putring(a, h, 5); padring(a, 0xff, left - 6); h[0] = 0x80; putring(a, h, 1);
            }
            break;
        }
        i = nx + 3;
    }
    a->frames++;
}
#define REPEAT "\0\0\0\1" CP_REPEAT_NAL
#define REPEATN (4 + CP_REPEAT_LEN)
static void qpop(avilive_t *a, int k)
{
    int i;
    for (i = 0; i < k; i++) free(a->q[i].d);
    memmove(a->q, a->q + k, (size_t)(a->qn - k) * sizeof(au_t)); a->qn -= k;
}

/* both parameter sets are here: the index and what goes in front of a key picture */
static void sets(avilive_t *a)
{
    unsigned char t[300]; int r, i, n = a->spsn + 4;
    if (!a->spsn || !a->ppsn) return;
    t[0] = t[1] = t[2] = 0; t[3] = 1; memcpy(t + 4, a->sps, (size_t)a->spsn);
    r = cp_dress(t, n, a->in, (int)sizeof a->in - a->ppsn - 4);
    if (r < 0) { a->errors++; a->have_sps = a->have_pps = 0; a->log("live video: this picture format cannot be shown (profile %d)", a->sps[1]); return; }
    for (i = 4; i + 2 < r && (a->in[i] || a->in[i + 1] || a->in[i + 2] != 1); i++) ;
    while (i > 4 && !a->in[i - 1]) i--;
    if (i + a->ppsn + 4 > (int)sizeof a->ps) return;
    memcpy(a->ps, a->in, (size_t)i); memcpy(a->ps + i, t, 4); memcpy(a->ps + i + 4, a->pps, (size_t)a->ppsn); a->psn = i + 4 + a->ppsn;
    memcpy(a->in + r, t, 4); memcpy(a->in + r + 4, a->pps, (size_t)a->ppsn); a->inn = r + 4 + a->ppsn;
    a->have_sps = a->have_pps = 1; if (!a->playing) header_mp4(a);
}
void avilive_push(avilive_t *a, const unsigned char *d, int n)
{
    int i = 0, key = 0, vcl = 0, o = 0, news = 0; unsigned char *b = (unsigned char *)malloc((size_t)n + n / 3 + 64);
    if (!b) { a->errors++; a->need_key = 1; return; }
    while (i + 3 < n) {
        int s, e, t;
        if ((i = next_code(d, i, n, 0)) + 3 >= n) break;
        s = i + 3; e = s;
        e = next_code(d, e, n, 1);
        t = d[s] & 31;
        if (t == 7 && e - s <= (int)sizeof a->sps) { if (a->spsn != e - s || memcmp(a->sps, d + s, (size_t)(e - s))) { memcpy(a->sps, d + s, (size_t)(e - s)); a->spsn = e - s; news = 1; } }
        else if (t == 8 && e - s <= (int)sizeof a->pps) { if (a->ppsn != e - s || memcmp(a->pps, d + s, (size_t)(e - s))) { memcpy(a->pps, d + s, (size_t)(e - s)); a->ppsn = e - s; news = 1; } }
        else if (t == 5 || t == 1) { b[o++] = 0; b[o++] = 0; b[o++] = 0; b[o++] = 1; memcpy(b + o, d + s, (size_t)(e - s)); o += e - s; vcl = 1; key |= t == 5; }     /* the rest (SEI and so on) is not needed */
        i = e;
    }
    if (news || !a->have_sps) sets(a);
    if (!vcl || !a->playing || (a->need_key && !key)) { free(b); return; }
    if (a->qn == QMAX) { a->dropped += a->qn; qpop(a, a->qn); a->need_key = 1; a->want_key = 1; if (!key) { free(b); return; } }
    if (key) { if (a->qn) { a->catchup++; a->dropped += a->qn; qpop(a, a->qn); } a->need_key = 0; }
    a->q[a->qn].d = b; a->q[a->qn].n = o; a->q[a->qn].key = key; a->q[a->qn].mark = a->mark_next; a->mark_next = 0; a->qn++;
}

void avilive_restart(avilive_t *a, long long now)
{
    unsigned char g[600];
    qpop(a, a->qn); a->end = 0; a->last = 0; a->want_at = 0; a->reads = a->seen = 0; a->seen_at = now; a->frames = 0; a->real = 0;
    memcpy(g, a->ps, (size_t)a->psn); memcpy(g + a->psn, REPEAT, REPEATN); sample(a, g, a->psn + REPEATN);      /* black until the first picture */
    a->need_key = 1; a->want_key = 1; a->last_want = now; a->playing = 1; a->t0 = now;
}

void avilive_tick(avilive_t *a, long long now)
{
    long due;
    if (!a->playing) return;
    if (a->reads != a->seen) { a->seen = a->reads; a->seen_at = now; }
    due = (long)((now - a->t0) * a->fps / 1000000) + a->lead;
    if (due - a->frames > a->fps * 2) { a->t0 += (long long)(due - a->frames) * 1000000 / a->fps; due = a->frames + 1; }  /* we were stopped */
    if ((a->need_key || a->qn > QDROP) && now - a->last_want > 2000000) { a->want_key = 1; a->last_want = now; }
    if (a->fmt != AVILIVE_AVI && due > a->samples) due = a->samples;
    while (a->frames < due) {
        int done = 0;
        if (a->reads && a->end - a->want_at >= HOLD * SAMPLE && now - a->seen_at < 2000000) { a->t0 = now - (long long)(a->frames - a->lead) * 1000000 / a->fps; a->held++; break; }
        if (a->qn && a->frames >= 2) {
            au_t *q = &a->q[0]; int k = q->key ? a->inn : 0, r = q->n + k; unsigned char *o = (unsigned char *)malloc((size_t)r + 1);
            if (r > SAMPLE - 64) { a->log("live video: picture of %d bytes is too big", r); if (r > a->toobig) a->toobig = r; r = -1; }
            if (o && r > 0) { memcpy(o, a->in, (size_t)k); memcpy(o + k, q->d, (size_t)q->n); sample(a, o, r); a->real++; done = 1; if (q->mark && a->mark_state == 1) { a->mark_state = 2; a->mark_end = a->end; } }
            else { a->errors++; a->need_key = 1; a->want_key = 1; a->last_want = now; qpop(a, a->qn - 1); }
            free(o); qpop(a, 1);
        }
        if (!done) {
            sample(a, (const unsigned char *)REPEAT, REPEATN);
        }
    }
}

/* MP4R: a place in the file stands for every round; meant is the one nearest to where the player read last */
static long read_round(avilive_t *a, long off, unsigned char *buf, long n)
{
    long long at; long k, done = 0;
    if (off < 0 || off >= a->size) return 0;
    if (off < a->hdrn) {
        k = a->hdrn - off < n ? a->hdrn - off : n; memcpy(buf, a->hdr + off, (size_t)k);
        if (k == n || a->last || a->end <= 0) return k;
        done = k; off += k; buf += k; n -= k;          /* the first read may go on into the pictures */
    }
    at = off - a->hdrn;
    if (a->last > at) at += (a->last - at + LAP / 2) / LAP * LAP;
    a->reads++; a->want_at = at;
    if (at > a->end + TAIL) return done;               /* looking for an index at the end: there is none */
    if (at < a->end - RING + 65536) return done ? done : AVILIVE_GONE;
    if (at >= a->end) return done ? done : AVILIVE_WAIT;
    k = a->end - at < n ? (long)(a->end - at) : n; n = k; a->last = at;
    if (a->mark_state == 2 && at + k >= a->mark_end) a->mark_state = 3;
    while (k > 0) { long o = (long)(at % RING), c = RING - o < k ? RING - o : k; memcpy(buf, a->ring + o, (size_t)c); buf += c; at += c; k -= c; }
    return done + n;
}
long avilive_read(avilive_t *a, long off, unsigned char *buf, long n)
{
    return read_round(a, off, buf, n);
}
void avilive_stats(avilive_t *a, char *s, int n)
{
    snprintf(s, (size_t)n, "%ld frames out (%ld from the phone), %ld KB, waiting %d, dropped %ld, errors %ld, jumps %ld, held %ld, %dx%d in %dx%d",
             a->frames, a->real, (long)(a->end / 1024), a->qn, a->dropped, a->errors, a->catchup, a->held, a->vw, a->vh, a->cw, a->ch);
}
