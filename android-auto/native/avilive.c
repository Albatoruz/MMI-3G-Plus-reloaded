/* Live AVI for the MMI's player (io-media-nvidia). Frames are narrowed (narrow.c), then written at exactly
 * fps frames per second: a frame from the phone if one is waiting, otherwise a tiny "repeat" frame. The player
 * shows frames by counting them, so this keeps it in step with real time and the delay constant. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "narrow.h"
#include "avilive.h"

/* MP4: the index is written before the frames exist, so every frame gets the same size and is padded up to it.
 * avilive_sample: seen 54673 bytes in Waze, 82387 to 103283 in an S25 Ultra's key frames. A bigger one is lost and the phone has to start its picture again (grey). */
long avilive_sample = 81920;
#define SAMPLE (a->sample)
#define RING (a->ringn)          /* 13 MB at 80 KB a picture: always the same number of pictures */
#define SAMPLES (1966080000L / SAMPLE)   /* the plain film has to stay below 2 GB (24000 pictures = 13 minutes at 80 KB) */
#define CHUNK 64                 /* MP4R: pictures per index entry, entries per round (34 s), length, room for reading on past the end of the round */
#define ROUND 16
#define SAMPLES_R 648000L
#define LAP ((long)CHUNK * ROUND * SAMPLE)
#define TAIL (SAMPLE * 22 + SAMPLE * 2 / 5)      /* 1792 KB at 80 KB a picture */
#define QMAX 64
#define QDROP 20                /* more waiting frames than this: ask for a key frame and jump to it */
typedef struct { unsigned char *d; int n, key, mark; } au_t;
struct avilive {
    narrow_t *nr; void (*log)(const char *, ...);
    int cw, ch, vw, vh, fps, lead;
    unsigned char ps[512]; int psn, have_sps, have_pps;
    unsigned char *hdr; int hdrn;
    int fmt; long samples, size, sample, ringn, toobig;
    unsigned char *ring; long long end;     /* produced bytes (virtual file length so far; MP4R: without the index) */
    int round; long long last;             /* MP4R: where the player read last */
    au_t q[QMAX]; int qn;
    int need_key, want_key, playing;
    long long t0, last_want; long frames, real, dropped, errors, catchup;
    int mark_next, mark_state; long long mark_end;   /* the key path log: the followed picture and where it ends in the film */
};
void avilive_mark_next(avilive_t *a) { a->mark_next = 1; a->mark_state = 1; }
int avilive_mark_state(avilive_t *a) { return a->mark_state; }

static void le32(unsigned char *p, unsigned long v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }
static void h4(avilive_t *a, const char *s) { memcpy(a->hdr + a->hdrn, s, 4); a->hdrn += 4; }
static void hv(avilive_t *a, unsigned long v) { le32(a->hdr + a->hdrn, v); a->hdrn += 4; }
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
static void header(avilive_t *a)
{
    unsigned long total = (unsigned long)((AVILIVE_SIZE / 4000) < 0x7fffffff ? AVILIVE_SIZE / 4000 : 0);
    a->hdrn = 0;
    h4(a, "RIFF"); hv(a, AVILIVE_SIZE - 8); h4(a, "AVI ");
    h4(a, "LIST"); hv(a, 4 + 64 + 12 + 64 + 48); h4(a, "hdrl");
    h4(a, "avih"); hv(a, 56); hv(a, 1000000UL / (unsigned long)a->fps); hv(a, 0); hv(a, 0); hv(a, 0);
    hv(a, total); hv(a, 0); hv(a, 1); hv(a, 0); hv(a, (unsigned long)a->vw); hv(a, (unsigned long)a->vh);
    hv(a, 0); hv(a, 0); hv(a, 0); hv(a, 0);
    h4(a, "LIST"); hv(a, 4 + 64 + 48); h4(a, "strl");
    h4(a, "strh"); hv(a, 56); h4(a, "vids"); h4(a, "H264"); hv(a, 0); hv(a, 0); hv(a, 0);
    hv(a, 1); hv(a, (unsigned long)a->fps); hv(a, 0); hv(a, total); hv(a, 0); hv(a, 0xffffffffUL); hv(a, 0);
    hv(a, 0); hv(a, (unsigned long)a->vw | (unsigned long)a->vh << 16);
    h4(a, "strf"); hv(a, 40); hv(a, 40); hv(a, (unsigned long)a->vw); hv(a, (unsigned long)a->vh); hv(a, 1 | 24UL << 16);
    h4(a, "H264"); hv(a, (unsigned long)(a->vw * a->vh * 3)); hv(a, 0); hv(a, 0); hv(a, 0); hv(a, 0);
    h4(a, "LIST"); hv(a, (unsigned long)(AVILIVE_SIZE - a->hdrn - 4)); h4(a, "movi");
}

avilive_t *avilive_new(int vw, int vh, int fps, int lead, void (*log)(const char *, ...))
{
    avilive_t *a = (avilive_t *)calloc(1, sizeof *a);
    if (!a) return 0;
    a->vw = vw & ~1; a->vh = vh & ~1; a->cw = (vw + 15) & ~15; a->ch = (vh + 15) & ~15;
    /* keep an empty strip inside the coded picture: without it, motion across the cut edge smears */
    if (a->cw - a->vw < 8 && a->cw + 16 <= 720) a->cw += 16;
    if (a->cw == 704) a->cw = 720;
    a->fps = fps; a->lead = lead; a->log = log;
    a->sample = avilive_sample < 32768 ? 32768 : avilive_sample > 262144 ? 262144 : avilive_sample;
    a->ringn = (13 * 1024 * 1024L) / 81920 * a->sample;
    a->nr = narrow_new(a->cw, a->ch); a->ring = (unsigned char *)malloc((size_t)RING); a->hdr = (unsigned char *)malloc(1024 + SAMPLES_R / CHUNK * 4);
    if (!a->nr || !a->ring || !a->hdr) { avilive_free(a); return 0; }
    narrow_visible(a->nr, a->vw, a->vh);
    header(a); a->size = AVILIVE_SIZE; a->end = a->hdrn; a->need_key = 1;
    return a;
}
void avilive_format(avilive_t *a, int fmt, long samples) {
    a->round = fmt == AVILIVE_MP4R; a->fmt = a->round ? AVILIVE_MP4 : fmt;
    a->samples = a->round ? SAMPLES_R : samples ? samples : SAMPLES;
}
long avilive_size(avilive_t *a) { return a->size; }
long avilive_too_big(avilive_t *a) { return a->toobig; }
void avilive_free(avilive_t *a)
{
    int i;
    if (!a) return;
    for (i = 0; i < a->qn; i++) free(a->q[i].d);
    narrow_free(a->nr); free(a->ring); free(a->hdr); free(a);
}
static void qpop(avilive_t *a, int k);
int avilive_ready(avilive_t *a) { return a->have_sps && a->have_pps; }
void avilive_idle(avilive_t *a, int forget)
{
    a->playing = 0; a->want_key = 0; a->need_key = 1; qpop(a, a->qn);
    if (forget) a->have_sps = a->have_pps = 0;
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
/* MP4 frame: NAL units with their length in front (parameter sets are in the index), filled up to SAMPLE bytes */
static void sample(avilive_t *a, const unsigned char *d, int n)
{
    long left = SAMPLE; int i = 0;
    while (i + 3 < n && !(d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1)) i++;
    i += 3;
    while (i < n) {
        int e = i, nx, last; unsigned char h[5]; long len;
        while (e + 2 < n && !(d[e] == 0 && d[e + 1] == 0 && d[e + 2] <= 1)) e++;
        if (e + 2 >= n) e = n;
        for (nx = e; nx + 2 < n && !(d[nx] == 0 && d[nx + 1] == 0 && d[nx + 2] == 1); nx++) ;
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
/* chunk = optional parameter sets + frame, Annex B */
static void chunk(avilive_t *a, int with_ps, const unsigned char *d, int n)
{
    if (a->fmt != AVILIVE_AVI) { sample(a, d, n); return; }
    {
    unsigned char h[8]; int t = (with_ps ? a->psn : 0) + n;
    memcpy(h, "00dc", 4); le32(h + 4, (unsigned long)t);
    putring(a, h, 8);
    if (with_ps) putring(a, a->ps, a->psn);
    putring(a, d, n);
    if (t & 1) putring(a, (const unsigned char *)"", 1);
    a->frames++;
    }
}
static void qpop(avilive_t *a, int k)
{
    int i;
    for (i = 0; i < k; i++) free(a->q[i].d);
    memmove(a->q, a->q + k, (size_t)(a->qn - k) * sizeof(au_t)); a->qn -= k;
}

void avilive_push(avilive_t *a, const unsigned char *d, int n)
{
    int i = 0, key = 0, vcl = 0, seen_ps = 0;
    while (i + 4 < n) {
        int s, e;
        if (!(d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1)) { i++; continue; }
        s = i + 3; e = s;
        while (e + 3 <= n && !(d[e] == 0 && d[e + 1] == 0 && d[e + 2] <= 1)) e++;
        if (e + 3 > n) e = n;
        {   int t = d[s] & 31;
            if (t == 7 || t == 8) {
                unsigned char o[256]; int r = narrow_nal(a->nr, d + s, e - s, o + 4, (int)sizeof o - 4);
                if (r <= 0) { a->errors++; a->log("live video: parameter set %d: %s", t, narrow_error(a->nr)); }
                else {
                    if (t == 7) { a->psn = 0; a->have_pps = 0; }
                    if (a->psn + r + 4 <= (int)sizeof a->ps) {
                        o[0] = o[1] = o[2] = 0; o[3] = 1; memcpy(a->ps + a->psn, o, (size_t)r + 4); a->psn += r + 4;
                        if (t == 7) a->have_sps = 1; else a->have_pps = 1;
                        if (a->fmt != AVILIVE_AVI && a->have_sps && a->have_pps && !a->playing) header_mp4(a);
                    }
                }
                seen_ps = 1;
            } else if (t == 5) { key = 1; vcl = 1; } else if (t == 1) vcl = 1;
        }
        i = e;
    }
    (void)seen_ps;
    if (!vcl || !a->playing) return;
    if (a->need_key && !key) return;
    if (a->qn == QMAX) { a->dropped += a->qn; qpop(a, a->qn); a->need_key = 1; a->want_key = 1; if (!key) return; }
    a->q[a->qn].d = (unsigned char *)malloc((size_t)n);
    if (!a->q[a->qn].d) { a->errors++; a->need_key = 1; return; }
    if (key) { if (a->qn) { a->catchup++; a->dropped += a->qn; { unsigned char *k = a->q[a->qn].d; a->q[a->qn].d = 0; i = a->qn; a->q[i].d = 0; qpop(a, i); a->q[0].d = k; a->qn = 0; } } a->need_key = 0; }
    memcpy(a->q[a->qn].d, d, (size_t)n); a->q[a->qn].n = n; a->q[a->qn].key = key; a->q[a->qn].mark = a->mark_next; a->mark_next = 0; a->qn++;
}

void avilive_restart(avilive_t *a, long long now)
{
    unsigned char g[8192]; int r;
    qpop(a, a->qn); a->end = 0; a->last = 0; a->frames = 0; a->real = 0;
    if (!a->round) putring(a, a->hdr, a->hdrn);
    r = narrow_grey(a->nr, g + 4, (int)sizeof g - 4);
    if (r > 0) { g[0] = g[1] = g[2] = 0; g[3] = 1; chunk(a, 1, g, r + 4); }
    else { a->errors++; a->log("live video: %s", narrow_error(a->nr)); }
    a->need_key = 1; a->want_key = 1; a->last_want = now; a->playing = 1; a->t0 = now;
}

void avilive_tick(avilive_t *a, long long now)
{
    long due;
    if (!a->playing) return;
    due = (long)((now - a->t0) * a->fps / 1000000) + a->lead;
    if (due - a->frames > a->fps * 2) { a->t0 += (long long)(due - a->frames) * 1000000 / a->fps; due = a->frames + 1; }  /* we were stopped */
    if ((a->need_key || a->qn > QDROP) && now - a->last_want > 2000000) { a->want_key = 1; a->last_want = now; }
    if (a->fmt != AVILIVE_AVI && due > a->samples) due = a->samples;
    while (a->frames < due) {
        int done = 0;
        if (a->qn && a->frames >= 2) {
            au_t *q = &a->q[0]; int cap = q->n * 2 + 4096, r; unsigned char *o = (unsigned char *)malloc((size_t)cap);
            r = o ? narrow_annexb(a->nr, q->d, q->n, o, cap) : -1;
            if (r > SAMPLE - 64 && a->fmt != AVILIVE_AVI) { a->log("live video: frame of %d bytes is too big", r); if (r > a->toobig) a->toobig = r; r = -1; }
            if (r > 0) {
                if (q->key) {                    /* drop parameter sets inside: chunk() adds ours */
                    int i = 0;
                    while (i + 5 < r && !(o[i] == 0 && o[i + 1] == 0 && o[i + 2] == 0 && o[i + 3] == 1 && (o[i + 4] & 31) == 5)) i++;
                    if (i + 5 < r) chunk(a, 1, o + i, r - i); else r = -1;
                } else chunk(a, 0, o, r);
            }
            if (r > 0) { a->real++; done = 1; if (q->mark && a->mark_state == 1) { a->mark_state = 2; a->mark_end = a->end; } }
            else {
                a->errors++; a->need_key = 1; a->want_key = 1; a->last_want = now;
                if (a->errors < 20) a->log("live video: frame not usable: %s", o ? narrow_error(a->nr) : "no memory");
                qpop(a, a->qn - 1);
            }
            free(o); qpop(a, 1);
        }
        if (!done) {
            unsigned char b[64]; int r = narrow_repeat(a->nr, b + 4, (int)sizeof b - 4);
            if (r < 0) { a->errors++; return; }
            b[0] = b[1] = b[2] = 0; b[3] = 1; chunk(a, 0, b, r + 4);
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
    long k;
    if (a->round) return read_round(a, off, buf, n);
    if (off >= a->size || off < 0) return 0;
    if (off > a->end + 1024 * 1024) return 0;       /* looking for an index at the end: there is none */
    if (off < a->end - RING + 65536) {
        if (off >= a->hdrn) return AVILIVE_GONE;
        k = a->hdrn - off < n ? a->hdrn - off : n; memcpy(buf, a->hdr + off, (size_t)k); return k;
    }
    k = (long)(a->end - off);
    if (k <= 0) return AVILIVE_WAIT;
    if (k > n) k = n;
    if (a->mark_state == 2 && off + k >= a->mark_end) a->mark_state = 3;
    n = k;
    while (k > 0) { long o = off % RING, c = RING - o < k ? RING - o : k; memcpy(buf, a->ring + o, (size_t)c); buf += c; off += c; k -= c; }
    return n;
}
void avilive_stats(avilive_t *a, char *s, int n)
{
    snprintf(s, (size_t)n, "%ld frames out (%ld from the phone), %ld KB, waiting %d, dropped %ld, errors %ld, jumps %ld, %dx%d in %dx%d",
             a->frames, a->real, (long)(a->end / 1024), a->qn, a->dropped, a->errors, a->catchup, a->vw, a->vh, a->cw, a->ch);
}
