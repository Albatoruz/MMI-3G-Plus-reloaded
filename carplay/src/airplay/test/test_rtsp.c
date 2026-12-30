/*
 * Offline test of the AirPlay RTSP/HTTP control codec (cp_rtsp). A fake transport stages an
 * iPhone-style request and captures our response; we parse the request and serve a reply, then
 * check the response line, the echoed CSeq, the Content-Length and the body. No car, no network.
 */
#include "cp_rtsp.h"

#include <stdio.h>
#include <string.h>

/* In-memory transport: `in` is what the "iPhone" sent (server reads it); `out` captures our reply. */
struct fake {
    const uint8_t *in;
    size_t in_len, in_pos;
    uint8_t out[4096];
    size_t out_len;
};

static int fake_read(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    struct fake *f = ctx;
    size_t n = f->in_len - f->in_pos;
    (void)timeout_ms;
    if (n == 0) return 0;                 /* EOF */
    if (n > maxlen) n = maxlen;
    if (n > 7) n = 7;                     /* hand it over in small chunks to exercise reassembly */
    memcpy(buf, f->in + f->in_pos, n);
    f->in_pos += n;
    return (int)n;
}

static int fake_write(void *ctx, const uint8_t *buf, size_t len)
{
    struct fake *f = ctx;
    if (f->out_len + len > sizeof f->out) return -1;
    memcpy(f->out + f->out_len, buf, len);
    f->out_len += len;
    return 0;
}

/* Minimal /info responder: records what was asked, returns a tiny placeholder body. A real
 * receiver answers with a binary-plist of its capabilities (model, displays, audio formats) — that
 * plist is the next piece; here we only prove the request/response framing. */
static const char INFO_BODY[] = "<plist>receiver-info-placeholder</plist>";

struct seen { char method[16]; char uri[128]; int cseq; int body_len; };

static void handler(const struct cp_rtsp_req *req, struct cp_rtsp_resp *resp, void *ctx)
{
    struct seen *s = ctx;
    strncpy(s->method, req->method, sizeof s->method - 1);
    strncpy(s->uri, req->uri, sizeof s->uri - 1);
    s->cseq = req->cseq;
    s->body_len = (int)req->body_len;

    if (strcmp(req->method, "GET") == 0 && strcmp(req->uri, "/info") == 0) {
        resp->status = 200; resp->status_text = "OK";
        resp->content_type = "application/x-apple-binary-plist";
        resp->body = (const uint8_t *)INFO_BODY;
        resp->body_len = sizeof INFO_BODY - 1;
    } else {
        resp->status = 404; resp->status_text = "Not Found";
    }
}

static int run_case(const char *title, const char *request,
                    const char *want_method, const char *want_uri, int want_cseq,
                    int want_status, int want_body)
{
    struct fake f;
    struct seen s;
    int rc, ok = 1;
    struct cp_rtsp_io io;

    memset(&f, 0, sizeof f);
    memset(&s, 0, sizeof s);
    f.in = (const uint8_t *)request;
    f.in_len = strlen(request);
    io.read = fake_read; io.write = fake_write; io.ctx = &f;

    rc = cp_rtsp_serve_one(&io, handler, &s, 1000);
    printf("-- %s\n", title);
    if (rc != 0) { printf("   serve_one rc=%d\n", rc); return 0; }
    printf("   parsed: method=%s uri=%s cseq=%d body=%d\n", s.method, s.uri, s.cseq, s.body_len);

    if (strcmp(s.method, want_method) != 0) { printf("   FAIL method\n"); ok = 0; }
    if (strcmp(s.uri, want_uri) != 0)       { printf("   FAIL uri\n"); ok = 0; }
    if (s.cseq != want_cseq)                { printf("   FAIL cseq\n"); ok = 0; }
    if (s.body_len != want_body)            { printf("   FAIL body len\n"); ok = 0; }

    f.out[f.out_len < sizeof f.out ? f.out_len : sizeof f.out - 1] = '\0';
    {
        char statline[32];
        snprintf(statline, sizeof statline, " %d ", want_status);
        if (!strstr((char *)f.out, statline)) { printf("   FAIL status %d\n", want_status); ok = 0; }
        if (want_cseq >= 0) {
            char cs[32]; snprintf(cs, sizeof cs, "CSeq: %d\r\n", want_cseq);
            if (!strstr((char *)f.out, cs)) { printf("   FAIL cseq echo\n"); ok = 0; }
        }
        if (want_status == 200 && !strstr((char *)f.out, "receiver-info-placeholder")) {
            printf("   FAIL body echo\n"); ok = 0;
        }
    }
    printf("   response: %.60s...\n", f.out);
    return ok;
}

int main(void)
{
    int ok = 1;

    /* GET /info with a CSeq, no body. */
    ok &= run_case("GET /info",
        "GET /info RTSP/1.0\r\nCSeq: 1\r\nUser-Agent: AirPlay/660\r\n\r\n",
        "GET", "/info", 1, 200, 0);

    /* POST /fp-setup with a small binary body (Content-Length honoured). */
    ok &= run_case("POST /fp-setup (body)",
        "POST /fp-setup RTSP/1.0\r\nCSeq: 2\r\nContent-Type: application/octet-stream\r\n"
        "Content-Length: 4\r\n\r\n\x01\x02\x03\x04",
        "POST", "/fp-setup", 2, 404, 4);

    printf("\nRESULT: %s\n", ok ? "PASS (RTSP/HTTP control codec parses requests and builds replies)" : "FAIL");
    return ok ? 0 : 1;
}
