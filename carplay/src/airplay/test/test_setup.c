/*
 * Offline test of the AirPlay SETUP/RECORD/TEARDOWN control flow (cp_airplay) over cp_rtsp.
 *  - session SETUP (no "streams"): reply carries eventPort + timingPort.
 *  - stream SETUP (a "streams" array with a video and an audio stream): reply echoes a "streams"
 *    array with an allocated dataPort per stream.
 *  - RECORD: 200.
 * Bodies are binary plists (cp_bplist). No car, no DRM, no network.
 */
#include "cp_rtsp.h"
#include "cp_airplay.h"
#include "cp_bplist.h"
#include "cp_plist.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct fake { const uint8_t *in; size_t in_len, in_pos; uint8_t out[4096]; size_t out_len; };
static int fr(void *c, uint8_t *b, size_t m, int t)
{ struct fake *f = c; size_t n = f->in_len - f->in_pos; (void)t; if (!n) return 0; if (n > m) n = m; if (n > 17) n = 17; memcpy(b, f->in + f->in_pos, n); f->in_pos += n; return (int)n; }
static int fw(void *c, const uint8_t *b, size_t l)
{ struct fake *f = c; if (f->out_len + l > sizeof f->out) return -1; memcpy(f->out + f->out_len, b, l); f->out_len += l; return 0; }

/* Build "METHOD uri RTSP/1.0" + CSeq + an optional binary-plist body, into buf. Returns total length. */
static int build_req(uint8_t *buf, const char *method, const char *uri, int cseq,
                     const unsigned char *body, size_t blen)
{
    int n = sprintf((char *)buf, "%s %s RTSP/1.0\r\nCSeq: %d\r\n", method, uri, cseq);
    if (blen) n += sprintf((char *)buf + n, "Content-Type: application/x-apple-binary-plist\r\n");
    n += sprintf((char *)buf + n, "Content-Length: %u\r\n\r\n", (unsigned)blen);
    if (blen) { memcpy(buf + n, body, blen); n += (int)blen; }
    return n;
}

/* Run one request against the airplay handler; return the parsed bplist reply body (or NULL), and
 * the status-line check result via *status_ok. */
static struct pl *run(struct airplay *ap, const char *method, const char *uri,
                      const unsigned char *body, size_t blen, int *status_ok)
{
    struct fake f; struct cp_rtsp_io io; uint8_t req[1024]; int n, i; size_t he = 0;
    struct pl *reply = NULL;
    n = build_req(req, method, uri, 5, body, blen);
    memset(&f, 0, sizeof f); f.in = req; f.in_len = (size_t)n;
    io.read = fr; io.write = fw; io.ctx = &f;
    if (cp_rtsp_serve_one(&io, airplay_rtsp_handler, ap, 1000) != 0) { *status_ok = 0; return NULL; }
    f.out[f.out_len < sizeof f.out ? f.out_len : sizeof f.out - 1] = '\0';
    *status_ok = strstr((char *)f.out, " 200 OK") != NULL;
    for (i = 0; i + 4 <= (int)f.out_len; i++) if (!memcmp(f.out + i, "\r\n\r\n", 4)) { he = (size_t)i + 4; break; }
    if (he && f.out_len > he) reply = bp_read(f.out + he, f.out_len - he);
    return reply;
}

int main(void)
{
    struct airplay ap;
    int ok = 1, st;
    long long ev = 0, tm = 0;
    struct pl *r;

    airplay_init(&ap, "Audi MMI 3G+", 800, 480);

    /* 1) session SETUP: empty dict body */
    printf("-- session SETUP\n");
    {
        unsigned char *b; size_t bl = 0; struct pl *d = pl_dict();
        pl_set(d, "timingProtocol", pl_string("NTP"));
        b = bp_write(d, &bl); pl_free(d);
        r = run(&ap, "SETUP", "rtsp://local/1", b, bl, &st); free(b);
        if (!st) { printf("   FAIL status\n"); ok = 0; }
        if (!r || pl_get_int(r, "eventPort", &ev) || pl_get_int(r, "timingPort", &tm)) { printf("   FAIL ports\n"); ok = 0; }
        else printf("   eventPort=%lld timingPort=%lld\n", ev, tm);
        pl_free(r);
    }

    /* 2) stream SETUP: a video (type 110) and an audio (type 96) stream */
    printf("-- stream SETUP (video + audio)\n");
    {
        unsigned char *b; size_t bl = 0;
        struct pl *d = pl_dict(), *arr = pl_array(), *v = pl_dict(), *au = pl_dict();
        const struct pl *out;
        pl_set(v, "type", pl_int(110)); pl_append(arr, v);
        pl_set(au, "type", pl_int(96)); pl_append(arr, au);
        pl_set(d, "streams", arr);
        b = bp_write(d, &bl); pl_free(d);
        r = run(&ap, "SETUP", "rtsp://local/1", b, bl, &st); free(b);
        if (!st) { printf("   FAIL status\n"); ok = 0; }
        out = r ? pl_get(r, "streams") : NULL;
        if (!out || pl_kind(out) != PLK_ARRAY || pl_count(out) != 2) { printf("   FAIL streams array\n"); ok = 0; }
        else {
            long long t0 = 0, p0 = 0, t1 = 0, p1 = 0;
            pl_get_int(pl_child_at(out, 0), "type", &t0); pl_get_int(pl_child_at(out, 0), "dataPort", &p0);
            pl_get_int(pl_child_at(out, 1), "type", &t1); pl_get_int(pl_child_at(out, 1), "dataPort", &p1);
            printf("   stream0 type=%lld dataPort=%lld; stream1 type=%lld dataPort=%lld\n", t0, p0, t1, p1);
            if (t0 != 110 || t1 != 96 || p0 == 0 || p1 == 0 || p0 == p1) { printf("   FAIL stream ports\n"); ok = 0; }
        }
        pl_free(r);
    }

    /* 3) RECORD -> 200 (no body) */
    printf("-- RECORD\n");
    r = run(&ap, "RECORD", "rtsp://local/1", NULL, 0, &st);
    if (!st) { printf("   FAIL status\n"); ok = 0; } else printf("   RECORD 200 OK\n");
    pl_free(r);

    airplay_free(&ap);
    printf("\nRESULT: %s\n", ok ? "PASS (SETUP allocates event/timing + per-stream ports; RECORD accepted)" : "FAIL");
    return ok ? 0 : 1;
}
