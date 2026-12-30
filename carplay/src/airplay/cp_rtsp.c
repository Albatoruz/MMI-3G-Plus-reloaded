/*
 * AirPlay control channel (RTSP/HTTP) — request parse + response build over a pluggable transport.
 * See cp_rtsp.h. Clean-room from the public AirPlay/RTSP protocol; no third-party code.
 */
#include "cp_rtsp.h"
#include "../cp_note.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HDR_MAX   4096      /* request line + headers */
#define BODY_MAX  32768     /* /info, SETUP etc. carry small plists; media uses other channels */

/* Case-insensitive match of a header name at the start of a line. */
static int hdr_is(const char *line, const char *name)
{
    size_t n = strlen(name);
    size_t i;
    for (i = 0; i < n; i++) {
        char a = line[i], b = name[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    return line[n] == ':';
}

/* Value after "Name:", skipping the colon and leading spaces. */
static const char *hdr_val(const char *line, const char *name)
{
    const char *p = line + strlen(name) + 1;      /* past "Name:" */
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static void copy_tok(char *dst, size_t dstsz, const char *src, size_t n)
{
    if (n >= dstsz) n = dstsz - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/*
 * Read bytes from io until the header terminator "\r\n\r\n" is present (or the buffer/limits are hit).
 * Returns the number of bytes up to and including the terminator, or <0 on error/timeout.
 * Any bytes already read past the terminator (start of body) are left in buf; *total is the fill.
 */
static int read_headers(const struct cp_rtsp_io *io, uint8_t *buf, size_t cap, int timeout_ms, size_t *total)
{
    size_t fill = 0;
    while (fill < cap) {
        int r;
        if (fill >= 4) {
            size_t i;
            for (i = 0; i + 4 <= fill; i++) {
                if (buf[i] == '\r' && buf[i+1] == '\n' && buf[i+2] == '\r' && buf[i+3] == '\n') {
                    *total = fill;
                    return (int)(i + 4);
                }
            }
        }
        r = io->read(io->ctx, buf + fill, cap - fill, timeout_ms);
        if (r <= 0) return -1;
        fill += (size_t)r;
    }
    return -1;      /* headers too large */
}

static int write_all(const struct cp_rtsp_io *io, const uint8_t *buf, size_t len)
{
    return io->write(io->ctx, buf, len);
}

int cp_rtsp_serve_one(const struct cp_rtsp_io *io, cp_rtsp_handler handler, void *ctx, int timeout_ms)
{
    static uint8_t hdr[HDR_MAX + 1], body[BODY_MAX];      /* one server, one thread */
    size_t fill = 0;
    int hlen;
    struct cp_rtsp_req req;
    struct cp_rtsp_resp resp;
    char line[1024];
    const char *p, *end, *sp1, *sp2, *eol;
    size_t content_len = 0, have_body;

    memset(&req, 0, sizeof req);
    req.cseq = -1;

    hlen = read_headers(io, hdr, HDR_MAX, timeout_ms, &fill);
    if (hlen < 0) return -1;
    hdr[fill] = '\0';       /* safe: read_headers succeeds only with fill < sizeof hdr */

    /* --- request line: METHOD SP URI SP VERSION CRLF --- */
    p = (const char *)hdr;
    eol = strstr(p, "\r\n");
    if (!eol) return -1;
    sp1 = memchr(p, ' ', (size_t)(eol - p));
    if (!sp1) return -1;
    sp2 = memchr(sp1 + 1, ' ', (size_t)(eol - (sp1 + 1)));
    if (!sp2) return -1;
    copy_tok(req.method, sizeof req.method, p, (size_t)(sp1 - p));
    copy_tok(req.uri, sizeof req.uri, sp1 + 1, (size_t)(sp2 - (sp1 + 1)));
    copy_tok(req.version, sizeof req.version, sp2 + 1, (size_t)(eol - (sp2 + 1)));

    /* --- headers --- */
    end = (const char *)hdr + hlen - 2;      /* the blank line's CRLF */
    p = eol + 2;
    while (p < end) {
        const char *le = strstr(p, "\r\n");
        size_t ll;
        if (!le || le > end) le = end;
        ll = (size_t)(le - p);
        if (ll == 0) break;
        copy_tok(line, sizeof line, p, ll);
        if (hdr_is(line, "CSeq"))
            req.cseq = atoi(hdr_val(line, "CSeq"));
        else if (hdr_is(line, "Content-Length"))
            content_len = (size_t)strtoul(hdr_val(line, "Content-Length"), NULL, 10);
        else if (hdr_is(line, "Content-Type"))
            copy_tok(req.content_type, sizeof req.content_type, hdr_val(line, "Content-Type"),
                     strlen(hdr_val(line, "Content-Type")));
        p = le + 2;
    }

    /* --- body: carry over what we already read past the header, then read the rest --- */
    if (content_len > BODY_MAX) return -1;
    have_body = fill - (size_t)hlen;
    if (have_body > content_len) {
        if (io->unread) io->unread(io->ctx, hdr + hlen + content_len, have_body - content_len);
        have_body = content_len;
    }
    if (have_body) memcpy(body, hdr + hlen, have_body);
    while (have_body < content_len) {
        int r = io->read(io->ctx, body + have_body, content_len - have_body, timeout_ms);
        if (r <= 0) return -1;
        have_body += (size_t)r;
    }
    req.body = content_len ? body : NULL;
    req.body_len = content_len;

    /* --- dispatch --- */
    memset(&resp, 0, sizeof resp);
    resp.status = 200;
    resp.status_text = "OK";
    handler(&req, &resp, ctx);
    if (resp.status >= 400) cp_note("AirPlay => %d to %s %s", resp.status, req.method, strncmp(req.uri, "rtsp:", 5) ? req.uri : "(session)");

    /* --- serialize response --- */
    {
        char head[512];
        int n = 0;
        const char *ver = req.version[0] ? req.version : "RTSP/1.0";
        n += snprintf(head + n, sizeof head - n, "%s %d %s\r\n",
                      ver, resp.status, resp.status_text ? resp.status_text : "OK");
        if (req.cseq >= 0)
            n += snprintf(head + n, sizeof head - n, "CSeq: %d\r\n", req.cseq);
        n += snprintf(head + n, sizeof head - n, "Server: AirPlay/1.0\r\n");
        if (resp.content_type)
            n += snprintf(head + n, sizeof head - n, "Content-Type: %s\r\n", resp.content_type);
        n += snprintf(head + n, sizeof head - n, "Content-Length: %u\r\n\r\n",
                      (unsigned)resp.body_len);
        if (n < 0 || (size_t)n >= sizeof head) return -1;
        if (write_all(io, (const uint8_t *)head, (size_t)n) != 0) return -1;
        if (resp.body_len && write_all(io, resp.body, resp.body_len) != 0) return -1;
    }
    return 0;
}
