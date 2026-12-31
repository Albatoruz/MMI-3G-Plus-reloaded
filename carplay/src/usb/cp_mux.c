/* usbmux over a pluggable bulk transport. Our own synchronous implementation (one connection
 * at a time, enough for lockdown); see cp_mux.h for the wire format and provenance. */
#include "cp_mux.h"
#include "../cp_note.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { PROTO_VERSION = 0, PROTO_CONTROL = 1, PROTO_SETUP = 2, PROTO_TCP = 6 };
enum { TH_SYN = 0x02, TH_RST = 0x04, TH_ACK = 0x10 };

#define HDR_V1 8
#define HDR_V2 16
#define TCP_HDR 20
#define MAGIC 0xfeedfaceu
#define MUX_MTU (3 * 16384)
/* Max TCP payload per frame. A frame the phone gives no answer to goes again in shorter pieces (AGAIN).
 *  In a tester's car every transfer that stood for 9 to 45 s was a full 254 byte one, small ones never did
 * (another developer: 389 and 600 bytes stood, 4 KB never went). Suspected, not proven: the MMI's USB chip cannot fetch a longer packet
 * in time while the memory is busy. So: 16 (mux header) + 20 (TCP header) + 92 = 128 bytes. cp_usb_tx counts how long each size takes. */
#define CP_MUX_SEG 92
static const uint8_t AGAIN[8] = { 92, 28, 60, 12, 44, 8, 20, 92 };       /* the same again mostly stands again (test9, 11) */
#define READ_SIZE 16384
#define RX_BUF (MUX_MTU + READ_SIZE)
#define OUR_WINDOW 131072
#define IB_CAP (OUR_WINDOW)          /* per-connection inbound buffer */

#define SB_CAP 32768
enum conn_state { C_CONNECTING, C_CONNECTED, C_REFUSED, C_CLOSED };

struct cp_mux_conn {
    struct cp_mux *m;
    uint16_t sport, dport;
    uint32_t tx_seq, tx_ack;
    enum conn_state state;
    /* what the phone has confirmed (its TCP "ack"). Our bytes from there on are kept in sb: after a channel reset nobody else can tell
     * whether a piece arrived, and a piece can also vanish (test10: the certificate went out among resets, the phone never answered it). */
    uint32_t acked;
    uint8_t sb[SB_CAP];
    size_t sb_len;
    int owe;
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
    int hold;                        /* in the middle of sending: do not send confirmations, the next piece carries one */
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
        put16(pkt + 12, m->tx_seq16);
        put16(pkt + 14, m->rx_seq16);
    }
    if (hlen) memcpy(pkt + mh, hdr, hlen);
    if (len)  memcpy(pkt + mh + hlen, data, len);
    rc = m->io.write(m->io.ctx, pkt, total);
    while (rc == 1 && proto != PROTO_TCP) rc = m->io.write(m->io.ctx, pkt, total);     /* TCP: the caller changes it */
    if (rc != 1 && mh == HDR_V2) m->tx_seq16++;
    free(pkt);
    return rc;
}

/* With data: 1 = did not arrive, cut it differently. Without: goes again here with a slightly smaller window, so the bytes differ. */
static int send_tcp(struct cp_mux *m, uint16_t sport, uint16_t dport, uint32_t seq, uint32_t ack,
                    uint8_t flags, const uint8_t *data, size_t len)
{
    uint8_t th[TCP_HDR];
    int rc, k = 0;
    put16(th, sport);
    put16(th + 2, dport);
    put32(th + 4, seq);
    put32(th + 8, ack);
    th[12] = (TCP_HDR / 4) << 4;
    th[13] = flags;
    put16(th + 14, OUR_WINDOW >> 8);
    th[16] = th[17] = th[18] = th[19] = 0;
    while ((rc = send_packet(m, PROTO_TCP, th, sizeof th, data, len)) == 1 && !len) { k++; put16(th + 14, (uint16_t)((OUR_WINDOW >> 8) - (k & 31) * 5)); }
    return rc;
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

static long long ms_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }

static void send_ack(struct cp_mux_conn *c)
{ if (c->m->hold) { c->owe = 1; return; } c->owe = 0; send_tcp(c->m, c->sport, c->dport, c->tx_seq, c->tx_ack, TH_ACK, NULL, 0); }

/* Handles one incoming TCP packet for the active connection. */
static void on_tcp(struct cp_mux *m, const uint8_t *th, size_t blen)
{
    struct cp_mux_conn *c = m->c;
    uint16_t to;
    uint32_t seq, ack;
    uint8_t flags;
    size_t off, len;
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
        c->acked = c->tx_seq;
        send_ack(c);
        send_ack(c);              /* the iPhone requires the duplicate ACK after SYN+ACK */
        c->state = C_CONNECTED;
        return;
    }
    if (flags & TH_RST) { cp_note("usbmux: the iPhone closed port %u; %u of our bytes confirmed, %u not", c->dport, c->acked - 1, c->tx_seq - c->acked); c->state = C_CLOSED; return; }
    if ((flags & TH_ACK) && ack - c->acked - 1 < c->sb_len) {        /* something new confirmed */
        size_t k = ack - c->acked;
        memmove(c->sb, c->sb + k, c->sb_len - k); c->sb_len -= k; c->acked = ack;
    }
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

/* Did the piece at tx_seq arrive after all? Reads until the phone's confirmation tells, 150 ms at most. 1 = yes, all n bytes. */
static int arrived(struct cp_mux_conn *c, size_t n)
{
    long long end = ms_now() + 150;
    c->m->hold = 1;
    while (c->state == C_CONNECTED && c->acked != c->tx_seq + (uint32_t)n && ms_now() < end) pump(c->m, 20);
    c->m->hold = 0;
    return c->acked == c->tx_seq + (uint32_t)n;
}
int cp_mux_send(struct cp_mux_conn *c, const uint8_t *buf, size_t len)
{
    size_t off = 0;
    unsigned k = 0;
    if (!c || c->state != C_CONNECTED) return -1;
    if (len == 0) return 0;
    /* Split into <=CP_MUX_SEG payloads (one bulk transfer each). Data frames carry ACK only,
     * never PSH: the iPhone rejects PSH|ACK (0x18) on this path. We don't wait for a per-segment
     * ACK (that gating is what stalls); segments go out back to back within the peer window. */
    while (off < len) {
        size_t n = len - off;
        int rc;
        if (n > AGAIN[k & 7]) n = AGAIN[k & 7];
        if (c->sb_len + n > SB_CAP) {                 /* confirms nothing at all: then keep only the newest */
            memmove(c->sb, c->sb + SB_CAP / 2, c->sb_len - SB_CAP / 2); c->sb_len -= SB_CAP / 2; c->acked += SB_CAP / 2;
        }
        memcpy(c->sb + c->sb_len, buf + off, n); c->sb_len += n;
        rc = send_tcp(c->m, c->sport, c->dport, c->tx_seq, c->tx_ack, TH_ACK, buf + off, n);
        if (rc == 1) {
            if (arrived(c, n)) { cp_note("usbmux: a piece had arrived after all, not sent twice"); c->m->tx_seq16++; }
            else {
                if (c->state != C_CONNECTED) return -1;
                c->sb_len -= n;
                if (++k >= 400) { cp_note("usbmux: a piece does not get through"); return -1; }
                continue;
            }
        } else if (rc) return -1;
        k = 0;
        c->tx_seq += (uint32_t)n;
        off += n;
    }
    if (c->owe) send_ack(c);
    return (int)len;
}

int cp_mux_recv(struct cp_mux_conn *c, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    size_t n;
    long long end = ms_now() + timeout_ms;
    if (!c) return -1;
    while (c->ib_off == c->ib_len) {
        if (c->state == C_CLOSED || c->state == C_REFUSED) return -1;
        c->ib_off = c->ib_len = 0;
        {
            long long now = ms_now();
            /* Bytes not confirmed yet are normal and are NEVER sent again here: the phone confirms late, and closed the line at once when it got some twice (test11). */
            if (pump(c->m, end > now ? (int)(end - now) : 0) < 0) {    /* timeout */
                if (timeout_ms >= 5000) cp_note("usbmux: port %u silent for %d s; %u of our bytes confirmed, %u not", c->dport, timeout_ms / 1000, c->acked - 1, (unsigned)c->sb_len);
                return 0;
            }
        }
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
