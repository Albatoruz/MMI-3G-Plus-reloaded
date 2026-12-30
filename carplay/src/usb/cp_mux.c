/* usbmux over a pluggable bulk transport. Our own synchronous implementation (one connection
 * at a time, enough for lockdown); see cp_mux.h for the wire format and provenance. */
#include "cp_mux.h"
#include "../cp_note.h"

#include <stdlib.h>
#include <string.h>

enum { PROTO_VERSION = 0, PROTO_CONTROL = 1, PROTO_SETUP = 2, PROTO_TCP = 6 };
enum { TH_SYN = 0x02, TH_RST = 0x04, TH_ACK = 0x10 };

#define HDR_V1 8
#define HDR_V2 16
#define TCP_HDR 20
#define MAGIC 0xfeedfaceu
#define MUX_MTU (3 * 16384)
/* Max TCP payload per frame. A real iPhone over this MMI's libusbdi will not process a larger
 * usbmux frame: 16 (mux v2 hdr) + 20 (TCP hdr) + 218 = 254 B fits one bulk transfer; bigger
 * frames (e.g. a 4 KB single transfer) time out on bulk OUT or are dropped. Confirmed on an
 * A8 D4 / K0942_4 by another developer's on-car testing (facts only, no code taken). So a
 * larger send (the ~4.5 KB Pair request) is split into >=218 B segments. */
#define CP_MUX_SEG 218
#define READ_SIZE 16384
#define RX_BUF (MUX_MTU + READ_SIZE)
#define OUR_WINDOW 131072
#define IB_CAP (OUR_WINDOW)          /* per-connection inbound buffer */

enum conn_state { C_CONNECTING, C_CONNECTED, C_REFUSED, C_CLOSED };

struct cp_mux_conn {
    struct cp_mux *m;
    uint16_t sport, dport;
    uint32_t tx_seq, tx_ack;
    enum conn_state state;
    uint8_t *ib;
    size_t ib_len, ib_off;
};

struct cp_mux {
    struct cp_mux_io io;
    int version;
    uint16_t tx_seq16, rx_seq16, next_sport;
    uint8_t rx[RX_BUF];
    size_t rxhave;
    uint8_t pkt[RX_BUF];
    struct cp_mux_conn *c;           /* the single active connection */
};

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put32(uint8_t *p, uint32_t v)
{ p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t get32(const uint8_t *p)
{ return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static int send_packet(struct cp_mux *m, int proto, const uint8_t *hdr, size_t hlen,
                       const uint8_t *data, size_t len)
{
    size_t mh = m->version >= 2 && proto != PROTO_VERSION ? HDR_V2 : HDR_V1;
    size_t total = mh + hlen + len;
    uint8_t *pkt;
    int rc;
    if (total > MUX_MTU || !(pkt = malloc(total)))
        return -1;
    put32(pkt, (uint32_t)proto);
    put32(pkt + 4, (uint32_t)total);
    if (mh == HDR_V2) {
        if (proto == PROTO_SETUP) { m->tx_seq16 = 0; m->rx_seq16 = 0xffff; }
        put32(pkt + 8, MAGIC);
        put16(pkt + 12, m->tx_seq16++);
        put16(pkt + 14, m->rx_seq16);
    }
    if (hlen) memcpy(pkt + mh, hdr, hlen);
    if (len)  memcpy(pkt + mh + hlen, data, len);
    rc = m->io.write(m->io.ctx, pkt, total);
    free(pkt);
    return rc;
}

static int send_tcp(struct cp_mux *m, uint16_t sport, uint16_t dport, uint32_t seq, uint32_t ack,
                    uint8_t flags, const uint8_t *data, size_t len)
{
    uint8_t th[TCP_HDR];
    put16(th, sport);
    put16(th + 2, dport);
    put32(th + 4, seq);
    put32(th + 8, ack);
    th[12] = (TCP_HDR / 4) << 4;
    th[13] = flags;
    put16(th + 14, OUR_WINDOW >> 8);
    th[16] = th[17] = th[18] = th[19] = 0;
    return send_packet(m, PROTO_TCP, th, sizeof th, data, len);
}

/* Reads one whole mux packet into m->pkt. Returns 1 and sets proto, body, blen; 0 on timeout. */
static int read_packet(struct cp_mux *m, int timeout_ms, int *proto, const uint8_t **body, size_t *blen)
{
    size_t total, mh;
    while (m->rxhave < HDR_V1) {
        int r = m->io.read(m->io.ctx, m->rx + m->rxhave, RX_BUF - m->rxhave, timeout_ms);
        if (r <= 0) return 0;
        m->rxhave += (size_t)r;
    }
    total = get32(m->rx + 4);
    if (total < HDR_V1 || total > RX_BUF) { m->rxhave = 0; return 0; }
    while (m->rxhave < total) {
        int r = m->io.read(m->io.ctx, m->rx + m->rxhave, RX_BUF - m->rxhave, timeout_ms);
        if (r <= 0) return 0;
        m->rxhave += (size_t)r;
    }
    memcpy(m->pkt, m->rx, total);
    memmove(m->rx, m->rx + total, m->rxhave - total);
    m->rxhave -= total;
    *proto = (int)get32(m->pkt);
    mh = m->version >= 2 && *proto != PROTO_VERSION ? HDR_V2 : HDR_V1;
    if (total < mh) return 0;
    if (mh == HDR_V2) m->rx_seq16 = get16(m->pkt + 14);
    *body = m->pkt + mh;
    *blen = total - mh;
    return 1;
}

static void send_ack(struct cp_mux_conn *c)
{ send_tcp(c->m, c->sport, c->dport, c->tx_seq, c->tx_ack, TH_ACK, NULL, 0); }

/* Handles one incoming TCP packet for the active connection. */
static void on_tcp(struct cp_mux *m, const uint8_t *th, size_t blen)
{
    struct cp_mux_conn *c = m->c;
    uint16_t to;
    uint32_t seq, ack;
    uint8_t flags;
    size_t off, len;
    (void)ack;
    if (blen < TCP_HDR || !c) return;
    to = get16(th + 2);
    seq = get32(th + 4);
    ack = get32(th + 8);
    flags = th[13];
    off = (size_t)(th[12] >> 4) * 4;
    if (off < TCP_HDR || off > blen) off = TCP_HDR;
    len = blen - off;
    if (to != c->sport) return;

    if (c->state == C_CONNECTING) {
        if (flags != (TH_SYN | TH_ACK)) { c->state = C_REFUSED; return; }
        c->tx_seq++;              /* our SYN consumed a sequence number */
        c->tx_ack = seq + 1;      /* their SYN */
        send_ack(c);
        send_ack(c);              /* the iPhone requires the duplicate ACK after SYN+ACK */
        c->state = C_CONNECTED;
        return;
    }
    if (flags & TH_RST) { cp_note("usbmux: the iPhone closed port %u", c->dport); c->state = C_CLOSED; return; }
    if (!(flags & TH_ACK) || !len) return;
    if (c->ib_len + len > IB_CAP) {
        send_tcp(m, c->sport, c->dport, c->tx_seq, c->tx_ack, TH_RST, NULL, 0);
        c->state = C_CLOSED;
        return;
    }
    memcpy(c->ib + c->ib_len, th + off, len);
    c->ib_len += len;
    c->tx_ack = seq + (uint32_t)len;
    send_ack(c);
}

/* Reads and dispatches one packet. Returns the protocol, or -1 on timeout. */
static int pump(struct cp_mux *m, int timeout_ms)
{
    int proto;
    const uint8_t *body;
    size_t blen;
    if (!read_packet(m, timeout_ms, &proto, &body, &blen))
        return -1;
    if (proto == PROTO_VERSION && blen >= 4) {
        uint32_t major = get32(body);
        m->version = major >= 2 ? 2 : major == 1 ? 1 : -1;
    } else if (proto == PROTO_TCP) {
        on_tcp(m, body, blen);
    }
    return proto;
}

struct cp_mux *cp_mux_open(const struct cp_mux_io *io, int timeout_ms)
{
    struct cp_mux *m = calloc(1, sizeof *m);
    uint8_t vh[12];
    int tries;
    if (!m) return NULL;
    m->io = *io;
    m->rx_seq16 = 0xffff;
    m->next_sport = 1;
    put32(vh, 2); put32(vh + 4, 0); put32(vh + 8, 0);
    if (send_packet(m, PROTO_VERSION, vh, sizeof vh, NULL, 0) != 0) { free(m); return NULL; }
    for (tries = 0; tries < 8 && m->version == 0; tries++)
        if (pump(m, timeout_ms) < 0) break;
    cp_note("usbmux: the iPhone %s", m->version > 0 ? "answered" : "did not answer");
    if (m->version <= 0) { free(m); return NULL; }
    if (m->version >= 2 && send_packet(m, PROTO_SETUP, NULL, 0, (const uint8_t *)"\x07", 1) != 0) {
        free(m); return NULL;
    }
    return m;
}

int cp_mux_version(const struct cp_mux *m) { return m ? m->version : 0; }

struct cp_mux_conn *cp_mux_connect(struct cp_mux *m, uint16_t port, int timeout_ms)
{
    struct cp_mux_conn *c;
    int tries;
    if (!m || m->c) return NULL;          /* one connection at a time */
    c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->ib = malloc(IB_CAP);
    if (!c->ib) { free(c); return NULL; }
    c->m = m;
    c->sport = m->next_sport++;
    c->dport = port;
    c->state = C_CONNECTING;
    m->c = c;
    if (send_tcp(m, c->sport, c->dport, 0, 0, TH_SYN, NULL, 0) != 0) c->state = C_REFUSED;
    for (tries = 0; tries < 16 && c->state == C_CONNECTING; tries++)
        if (pump(m, timeout_ms) < 0) break;
    if (c->state != C_CONNECTED) { cp_note("usbmux: port %u: %s", c->dport, c->state == C_REFUSED ? "refused" : "no answer"); m->c = NULL; free(c->ib); free(c); return NULL; }
    return c;
}

int cp_mux_send(struct cp_mux_conn *c, const uint8_t *buf, size_t len)
{
    size_t off = 0;
    if (!c || c->state != C_CONNECTED) return -1;
    if (len == 0) return 0;
    /* Split into <=CP_MUX_SEG payloads (one bulk transfer each). Data frames carry ACK only,
     * never PSH: the iPhone rejects PSH|ACK (0x18) on this path. We don't wait for a per-segment
     * ACK (that gating is what stalls); segments go out back to back within the peer window. */
    while (off < len) {
        size_t n = len - off;
        if (n > CP_MUX_SEG) n = CP_MUX_SEG;
        if (send_tcp(c->m, c->sport, c->dport, c->tx_seq, c->tx_ack, TH_ACK, buf + off, n) != 0)
            return -1;
        c->tx_seq += (uint32_t)n;
        off += n;
    }
    return (int)len;
}

int cp_mux_recv(struct cp_mux_conn *c, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    size_t n;
    if (!c) return -1;
    while (c->ib_off == c->ib_len) {
        if (c->state == C_CLOSED || c->state == C_REFUSED) return -1;
        c->ib_off = c->ib_len = 0;
        if (pump(c->m, timeout_ms) < 0) return 0;     /* timeout */
    }
    n = c->ib_len - c->ib_off;
    if (n > maxlen) n = maxlen;
    memcpy(buf, c->ib + c->ib_off, n);
    c->ib_off += n;
    return (int)n;
}

void cp_mux_close(struct cp_mux_conn *c)
{
    if (!c) return;
    if (c->state == C_CONNECTED)
        send_tcp(c->m, c->sport, c->dport, c->tx_seq, c->tx_ack, TH_RST, NULL, 0);
    if (c->m && c->m->c == c) c->m->c = NULL;
    free(c->ib);
    free(c);
}

void cp_mux_free(struct cp_mux *m)
{
    if (!m) return;
    if (m->c) cp_mux_close(m->c);
    free(m);
}
