/* A pretend iPhone speaking usbmux, with an in-memory transport, for the PC test of cp_mux.
 * It answers the version packet (version 2), completes the TCP handshake on any port, and
 * echoes back whatever bytes are sent on a connection. Deterministic and thread-free: the
 * phone is pumped whenever the host writes or reads. Not a capture; a model of the protocol. */
#include "cp_mux.h"

#include <stdlib.h>
#include <string.h>

enum { PROTO_VERSION = 0, PROTO_SETUP = 2, PROTO_TCP = 6 };
enum { TH_SYN = 0x02, TH_RST = 0x04, TH_ACK = 0x10 };
#define HDR_V1 8
#define HDR_V2 16
#define TCP_HDR 20
#define MAGIC 0xfeedfaceu
#define BUF (256 * 1024)

static struct {
    uint8_t h2p[BUF]; size_t h2p_len;          /* host -> phone */
    uint8_t p2h[BUF]; size_t p2h_len, p2h_off;  /* phone -> host */
    int version;
    uint16_t tx16, rx16;
    int connected;
    uint16_t sport, dport;        /* as seen from the host: host's source/dest */
    uint32_t phone_seq;
    uint32_t recv_next;           /* next contiguous sequence we expect from the host */
    uint8_t rxmsg[256 * 1024];    /* reassembly of the host's TCP stream (service mode) */
    size_t rxmsg_len;
} P;

/* Optional service: given one inbound message, writes a reply (*outlen). If unset, the phone
 * echoes bytes back (used by the plain mux test). */
static int (*g_svc)(const uint8_t *in, size_t inlen, uint8_t *out, size_t *outlen);
void cp_mux_fake_set_service(int (*fn)(const uint8_t *, size_t, uint8_t *, size_t *)) { g_svc = fn; }

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put32(uint8_t *p, uint32_t v)
{ p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t get32(const uint8_t *p)
{ return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static void enqueue(int proto, const uint8_t *hdr, size_t hlen, const uint8_t *data, size_t len)
{
    size_t mh = P.version >= 2 && proto != PROTO_VERSION ? HDR_V2 : HDR_V1;
    size_t total = mh + hlen + len;
    uint8_t *p;
    if (P.p2h_len + total > BUF) return;
    p = P.p2h + P.p2h_len;
    put32(p, (uint32_t)proto);
    put32(p + 4, (uint32_t)total);
    if (mh == HDR_V2) { put32(p + 8, MAGIC); put16(p + 12, P.tx16++); put16(p + 14, P.rx16); }
    if (hlen) memcpy(p + mh, hdr, hlen);
    if (len) memcpy(p + mh + hlen, data, len);
    P.p2h_len += total;
}

static void send_tcp(uint16_t sport, uint16_t dport, uint32_t seq, uint32_t ack, uint8_t flags,
                     const uint8_t *data, size_t len)
{
    uint8_t th[TCP_HDR];
    memset(th, 0, sizeof th);
    put16(th, sport); put16(th + 2, dport);
    put32(th + 4, seq); put32(th + 8, ack);
    th[12] = (TCP_HDR / 4) << 4; th[13] = flags; put16(th + 14, 512);
    enqueue(PROTO_TCP, th, sizeof th, data, len);
}

int fake_holes;
static void on_tcp(const uint8_t *th, size_t blen)
{
    uint16_t from = get16(th), to = get16(th + 2);
    uint32_t seq = get32(th + 4);
    uint8_t flags = th[13];
    size_t off = (size_t)(th[12] >> 4) * 4, len;
    if (off < TCP_HDR || off > blen) off = TCP_HDR;
    len = blen - off;
    if (flags & TH_RST) { P.connected = 0; return; }
    if (flags == TH_SYN) {                      /* open: reply SYN|ACK */
        P.sport = from; P.dport = to;           /* host's source=from, dest=to */
        P.phone_seq = 0;
        send_tcp(to, from, 0, seq + 1, TH_SYN | TH_ACK, NULL, 0);
        P.phone_seq = 1;                         /* our SYN consumed one */
        P.connected = 1; P.recv_next = seq + 1;
        return;
    }
    if (!P.connected) return;
    if ((flags & TH_ACK) && len) {               /* data: reply via the service, or echo */
        if (seq != P.recv_next) { fake_holes++; send_tcp(to, from, P.phone_seq, P.recv_next, TH_RST, NULL, 0); P.connected = 0; return; }     /* not the next one: closes, as in test11 */
        P.recv_next = seq + (uint32_t)len;
        if (g_svc) {
            /* Reassemble the host's stream, then answer each whole [len][xml] message, exactly
             * as a real iPhone does (it waits for the complete length-prefixed request). */
            if (P.rxmsg_len + len <= sizeof P.rxmsg) { memcpy(P.rxmsg + P.rxmsg_len, th + off, len); P.rxmsg_len += len; }
            for (;;) {
                static uint8_t out[64 * 1024];
                size_t outlen = 0;
                uint32_t mlen;
                if (P.rxmsg_len < 4) break;
                mlen = get32(P.rxmsg);
                if (P.rxmsg_len < (size_t)4 + mlen) break;
                if (g_svc(P.rxmsg, 4 + mlen, out, &outlen) == 0 && outlen) {
                    send_tcp(to, from, P.phone_seq, P.recv_next, TH_ACK, out, outlen);
                    P.phone_seq += (uint32_t)outlen;
                }
                memmove(P.rxmsg, P.rxmsg + 4 + mlen, P.rxmsg_len - (4 + mlen));
                P.rxmsg_len -= (size_t)4 + mlen;
            }
        } else {
            send_tcp(to, from, P.phone_seq, P.recv_next, TH_ACK, th + off, len);
            P.phone_seq += (uint32_t)len;
        }
    }
}

static void pump(void)
{
    size_t i = 0;
    while (P.h2p_len - i >= HDR_V1) {
        const uint8_t *p = P.h2p + i;
        int proto = (int)get32(p);
        size_t total = get32(p + 4), mh;
        if (total < HDR_V1 || i + total > P.h2p_len) break;
        mh = P.version >= 2 && proto != PROTO_VERSION ? HDR_V2 : HDR_V1;
        if (proto == PROTO_VERSION) {
            uint8_t vb[8]; put32(vb, 2); put32(vb + 4, 0);
            P.version = 2;                        /* the host offered version 2 */
            enqueue(PROTO_VERSION, vb, sizeof vb, NULL, 0);
        } else if (proto == PROTO_SETUP) {
            /* nothing to answer */
        } else if (proto == PROTO_TCP && total >= mh + TCP_HDR) {
            on_tcp(p + mh, total - mh);
        }
        i += total;
    }
    /* drop the consumed bytes */
    if (i) { memmove(P.h2p, P.h2p + i, P.h2p_len - i); P.h2p_len -= i; }
}

static int fake_write(void *ctx, const uint8_t *buf, size_t len)
{
    (void)ctx;
    if (P.h2p_len + len > BUF) return -1;
    memcpy(P.h2p + P.h2p_len, buf, len);
    P.h2p_len += len;
    pump();
    return 0;
}

static int fake_read(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    size_t n;
    (void)ctx; (void)timeout_ms;
    if (P.p2h_off == P.p2h_len) { P.p2h_off = P.p2h_len = 0; pump(); }
    if (P.p2h_off == P.p2h_len) return 0;        /* nothing: timeout */
    n = P.p2h_len - P.p2h_off;
    if (n > maxlen) n = maxlen;
    memcpy(buf, P.p2h + P.p2h_off, n);
    P.p2h_off += n;
    return (int)n;
}

void cp_mux_fake_io(struct cp_mux_io *io)
{
    memset(&P, 0, sizeof P);
    P.rx16 = 0xffff;
    io->write = fake_write;
    io->read = fake_read;
    io->ctx = 0;
}
