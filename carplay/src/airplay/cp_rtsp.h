/*
 * AirPlay control channel (RTSP/HTTP). In wired CarPlay the head unit is the AirPlay *receiver*:
 * the iPhone opens a TCP connection (over the IPv6 link we bring up with lwIP) and drives an
 * HTTP/RTSP-style exchange — GET /info, POST /fp-setup (FairPlay), SETUP (streams), RECORD,
 * SET_PARAMETER, TEARDOWN. This module parses one request and writes one response over a pluggable
 * byte transport, so the protocol logic is testable off the car and later runs over an lwIP socket.
 *
 * This is the control-message layer only; FairPlay, the media streams, the H.264 decode and the
 * screen are layers above/beside it. Our own code (clean-room, from the public AirPlay protocol).
 */
#ifndef CP_RTSP_H
#define CP_RTSP_H

#include <stddef.h>
#include <stdint.h>

struct cp_rtsp_io {
    int (*write)(void *ctx, const uint8_t *buf, size_t len);              /* 0 ok */
    int (*read)(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms);  /* >0/0/<0 */
    void *ctx;
    void (*unread)(void *ctx, const uint8_t *buf, size_t len);            /* bytes of the next request that came along; may be 0 */
};

#define CP_RTSP_MAX_URI 128
#define CP_RTSP_MAX_CT  64
#define CP_RTSP_MAX_VER 16
#define CP_RTSP_MAX_METHOD 16

struct cp_rtsp_req {
    char method[CP_RTSP_MAX_METHOD];
    char uri[CP_RTSP_MAX_URI];
    char version[CP_RTSP_MAX_VER];      /* "RTSP/1.0" or "HTTP/1.1", echoed in the reply */
    char content_type[CP_RTSP_MAX_CT];
    int cseq;                            /* CSeq header, -1 if absent */
    const uint8_t *body;                 /* points into the parser's buffer */
    size_t body_len;
};

struct cp_rtsp_resp {
    int status;                          /* 200, 400, ... */
    const char *status_text;             /* "OK", ... */
    const char *content_type;            /* NULL for none */
    const uint8_t *body;
    size_t body_len;
};

/* A request handler fills *resp (pointing to storage it owns/keeps valid until the write). */
typedef void (*cp_rtsp_handler)(const struct cp_rtsp_req *req, struct cp_rtsp_resp *resp, void *ctx);

/* Reads one request, calls handler, writes the response. Returns 0 on success, <0 on error. */
int cp_rtsp_serve_one(const struct cp_rtsp_io *io, cp_rtsp_handler handler, void *ctx, int timeout_ms);

#endif /* CP_RTSP_H */
