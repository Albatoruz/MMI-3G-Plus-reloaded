/*
 * Offline test of the FairPlay /fp-setup framing (cp_fairplay) and its path through cp_rtsp/cp_airplay.
 * It exercises CONTROL FLOW ONLY, with the test stub provider — it does not implement FairPlay and a
 * real iPhone would reject the stub's bytes. Checks: phase classification, provider dispatch, and that
 * POST /fp-setup returns an octet-stream reply of the right size. No car, no FairPlay key material.
 */
#include "cp_fairplay.h"
#include "cp_rtsp.h"
#include "cp_airplay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* fake transport: staged request in, captured reply out (as in the other airplay tests) */
struct fake { const uint8_t *in; size_t in_len, in_pos; uint8_t out[4096]; size_t out_len; };
static int fr(void *c, uint8_t *b, size_t m, int t)
{ struct fake *f = c; size_t n = f->in_len - f->in_pos; (void)t; if (!n) return 0; if (n > m) n = m; if (n > 13) n = 13; memcpy(b, f->in + f->in_pos, n); f->in_pos += n; return (int)n; }
static int fw(void *c, const uint8_t *b, size_t l)
{ struct fake *f = c; if (f->out_len + l > sizeof f->out) return -1; memcpy(f->out + f->out_len, b, l); f->out_len += l; return 0; }

static int test_classify(void)
{
    uint8_t p1[16], p2[164], bad[16];
    int ok = 1;
    memset(p1, 0, sizeof p1); memcpy(p1, "FPLY", 4); p1[4] = 3; p1[5] = 1;
    memset(p2, 0, sizeof p2); memcpy(p2, "FPLY", 4); p2[4] = 3; p2[5] = 1; p2[6] = 2;
    memset(bad, 7, sizeof bad);
    if (cp_fp_classify(p1, sizeof p1) != CP_FP_PHASE1) { printf("   FAIL classify p1\n"); ok = 0; }
    if (cp_fp_classify(p2, sizeof p2) != CP_FP_PHASE2) { printf("   FAIL classify p2\n"); ok = 0; }
    if (cp_fp_classify(bad, sizeof bad) != CP_FP_BAD)  { printf("   FAIL classify bad\n"); ok = 0; }
    if (cp_fp_classify(p1, 8) != CP_FP_BAD)            { printf("   FAIL classify short\n"); ok = 0; }
    printf("   classify: phase1/phase2/bad/short all correct\n");
    return ok;
}

static int test_handle_stub(void)
{
    const struct cp_fp_provider *p = cp_fp_stub();
    uint8_t req[16], out[160]; size_t olen = 0;
    int ok = 1;
    memset(req, 0, sizeof req); memcpy(req, "FPLY", 4); req[4] = 3; req[5] = 1;
    if (cp_fp_handle(p, req, sizeof req, out, sizeof out, &olen) != 0 || olen != 142) { printf("   FAIL phase1 handle (olen=%u)\n", (unsigned)olen); ok = 0; }
    else printf("   phase1 stub reply: %u bytes\n", (unsigned)olen);
    { uint8_t req2[164]; size_t o2 = 0; memset(req2, 1, sizeof req2); memcpy(req2, "FPLY", 4);
      if (cp_fp_handle(p, req2, sizeof req2, out, sizeof out, &o2) != 0 || o2 != 32) { printf("   FAIL phase2 handle (olen=%u)\n", (unsigned)o2); ok = 0; }
      else printf("   phase2 stub reply: %u bytes\n", (unsigned)o2); }
    return ok;
}

static int test_rtsp_flow(void)
{
    struct airplay ap;
    struct fake f;
    struct cp_rtsp_io io;
    uint8_t req[256];
    int n = 0, ok = 1, rc;
    size_t hdr_end = 0, body_len; int i;

    airplay_init(&ap, "Audi MMI 3G+", 800, 480);
    airplay_set_fairplay(&ap, cp_fp_stub());

    /* POST /fp-setup with a 16-byte FPLY phase-1 body */
    n += sprintf((char *)req + n, "POST /fp-setup RTSP/1.0\r\nCSeq: 3\r\n"
                 "Content-Type: application/octet-stream\r\nContent-Length: 16\r\n\r\n");
    memcpy(req + n, "FPLY", 4); req[n+4] = 3; req[n+5] = 1; memset(req + n + 6, 0, 10); n += 16;

    memset(&f, 0, sizeof f);
    f.in = req; f.in_len = (size_t)n;
    io.read = fr; io.write = fw; io.ctx = &f;

    rc = cp_rtsp_serve_one(&io, airplay_rtsp_handler, &ap, 1000);
    if (rc != 0) { printf("   serve_one rc=%d\n", rc); airplay_free(&ap); return 0; }

    f.out[f.out_len < sizeof f.out ? f.out_len : sizeof f.out - 1] = '\0';
    if (!strstr((char *)f.out, " 200 OK")) { printf("   FAIL status\n"); ok = 0; }
    if (!strstr((char *)f.out, "application/octet-stream")) { printf("   FAIL content-type\n"); ok = 0; }
    for (i = 0; i + 4 <= (int)f.out_len; i++) if (!memcmp(f.out + i, "\r\n\r\n", 4)) { hdr_end = (size_t)i + 4; break; }
    body_len = hdr_end ? f.out_len - hdr_end : 0;
    printf("   POST /fp-setup -> 200, octet-stream, %u-byte reply body\n", (unsigned)body_len);
    if (body_len != 142) { printf("   FAIL reply body size\n"); ok = 0; }

    airplay_free(&ap);
    return ok;
}

int main(void)
{
    int ok = 1;
    printf("-- fp classify\n");           ok &= test_classify();
    printf("-- fp handle (stub)\n");       ok &= test_handle_stub();
    printf("-- POST /fp-setup over RTSP\n"); ok &= test_rtsp_flow();
    printf("\nRESULT: %s\n", ok ? "PASS (fp-setup framing + dispatch; real FairPlay transform is a swappable backend)" : "FAIL");
    return ok ? 0 : 1;
}
