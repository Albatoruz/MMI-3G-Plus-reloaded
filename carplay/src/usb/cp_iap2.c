/* iAP2 link layer. See cp_iap2.h. Our own code. */
#include "cp_iap2.h"
#include "../cp_note.h"

#include <stdlib.h>
#include <string.h>

enum { SOP0 = 0xFF, SOP1 = 0x5A };
enum { CTL_SYN = 0x80, CTL_ACK = 0x40, CTL_EAK = 0x20, CTL_RST = 0x10, CTL_SLP = 0x08 };
enum { SESS_CONTROL = 0x00, SESS_FILE = 0x01, SESS_EA = 0x02 };

#define HDR 9                 /* SOP(2) len(2) control seq ack session hdr-cksum */
#define IAP2_BUF 8192

/* What both sides send before the first packet (public iAP2 detection sequence). */
static const uint8_t MARKER[6] = { 0xFF, 0x55, 0x02, 0x00, 0xEE, 0x10 };

struct cp_iap2 {
    int no_acks;               /* the phone agreed to a link without acknowledgements (USB loses nothing) */
    struct cp_iap2_io io;
    uint8_t tx_seq, rx_seq;
    uint8_t rx[IAP2_BUF];
    size_t rxhave;
};

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

/* iAP2 checksum: the bytes plus the checksum sum to 0 mod 256. */
static uint8_t cksum(const uint8_t *p, size_t n)
{
    unsigned s = 0;
    size_t i;
    for (i = 0; i < n; i++) s += p[i];
    return (uint8_t)((0x100 - (s & 0xFF)) & 0xFF);
}

static int send_pkt(struct cp_iap2 *h, uint8_t control, uint8_t session,
                    const uint8_t *payload, size_t plen)
{
    uint8_t buf[IAP2_BUF];
    size_t total = HDR + (plen ? plen + 1 : 0);
    if (total > sizeof buf) return -1;
    buf[0] = SOP0; buf[1] = SOP1;
    put16(buf + 2, (uint16_t)total);
    buf[4] = control; buf[5] = h->tx_seq; buf[6] = h->rx_seq; buf[7] = session;
    buf[8] = cksum(buf, 8);
    if (plen) { memcpy(buf + 9, payload, plen); buf[9 + plen] = cksum(payload, plen); }
    return h->io.write(h->io.ctx, buf, total) == 0 ? 0 : -1;
}

/* Reads one whole link packet. Returns 1 (sets control, session, payload; *plen is in/out max),
 * 0 on timeout, <0 on framing error. */
static int read_pkt(struct cp_iap2 *h, int timeout_ms, uint8_t *control, uint8_t *session,
                    uint8_t *payload, size_t *plen)
{
    size_t total, pl;
    while (h->rxhave < 4) {
        int r = h->io.read(h->io.ctx, h->rx + h->rxhave, sizeof h->rx - h->rxhave, timeout_ms);
        if (r <= 0) return 0;
        h->rxhave += (size_t)r;
    }
    while (h->rx[0] == MARKER[0] && h->rx[1] == MARKER[1]) {      /* the phone's greeting, may come more than once */
        while (h->rxhave < sizeof MARKER) {
            int r = h->io.read(h->io.ctx, h->rx + h->rxhave, sizeof h->rx - h->rxhave, timeout_ms);
            if (r <= 0) return 0;
            h->rxhave += (size_t)r;
        }
        if (memcmp(h->rx, MARKER, sizeof MARKER)) { h->rxhave = 0; return -1; }
        h->rxhave -= sizeof MARKER;
        memmove(h->rx, h->rx + sizeof MARKER, h->rxhave);
        while (h->rxhave < 4) {
            int r = h->io.read(h->io.ctx, h->rx + h->rxhave, sizeof h->rx - h->rxhave, timeout_ms);
            if (r <= 0) return 0;
            h->rxhave += (size_t)r;
        }
    }
    if (h->rx[0] != SOP0 || h->rx[1] != SOP1) { h->rxhave = 0; return -1; }
    total = get16(h->rx + 2);
    if (total < HDR || total > sizeof h->rx) { h->rxhave = 0; return -1; }
    while (h->rxhave < total) {
        int r = h->io.read(h->io.ctx, h->rx + h->rxhave, sizeof h->rx - h->rxhave, timeout_ms);
        if (r <= 0) return 0;
        h->rxhave += (size_t)r;
    }
    *control = h->rx[4];
    *session = h->rx[7];
    h->rx_seq = h->rx[5];                      /* remember the peer's sequence number */
    pl = total > HDR ? total - HDR - 1 : 0;
    if (pl && payload) { if (pl > *plen) pl = *plen; memcpy(payload, h->rx + 9, pl); }
    *plen = pl;
    memmove(h->rx, h->rx + total, h->rxhave - total);
    h->rxhave -= total;
    return 1;
}

struct cp_iap2 *cp_iap2_open(const struct cp_iap2_io *io, int timeout_ms)
{
    struct cp_iap2 *h = calloc(1, sizeof *h);
    uint8_t syn[32], ctl = 0, sess, pl[256];
    size_t n = 0, pn;
    int tries;
    if (!h) return NULL;
    h->io = *io;

    /* Link Synchronisation Payload: link params, then our session definitions. */
    syn[n++] = 0x01;                           /* link version */
    syn[n++] = 0x04;                           /* max outstanding packets */
    put16(syn + n, 2048); n += 2;              /* max received packet length */
    put16(syn + n, 0); n += 2;                 /* no retransmissions, no acknowledgements: the cable loses nothing */
    put16(syn + n, 0); n += 2;
    syn[n++] = 0;                              /* max retransmissions */
    syn[n++] = 0;                              /* max cumulative acks */
    syn[n++] = CP_IAP2_CONTROL_SESSION; syn[n++] = SESS_CONTROL; syn[n++] = 0x02;
    syn[n++] = CP_IAP2_EA_SESSION;      syn[n++] = SESS_EA;      syn[n++] = 0x01;

    if (h->io.write(h->io.ctx, MARKER, sizeof MARKER) != 0) { cp_note("iAP2: greeting not sent"); free(h); return NULL; }
    if (send_pkt(h, CTL_SYN, 0, syn, n) != 0) { free(h); return NULL; }
    h->tx_seq++;                               /* the SYN consumes a sequence number */

    for (tries = 0; tries < 8; tries++) {
        pn = sizeof pl;
        if (read_pkt(h, timeout_ms, &ctl, &sess, pl, &pn) < 0) { cp_note("iAP2: no iAP2 packet in what the iPhone sent"); free(h); return NULL; }
        if ((ctl & CTL_SYN) && (ctl & CTL_ACK)) break;
        ctl = 0;
    }
    if (!((ctl & CTL_SYN) && (ctl & CTL_ACK))) { cp_note("iAP2: the iPhone did not agree to a link (%d tries)", tries); free(h); return NULL; }

    h->no_acks = pn >= 10 && pl[9] == 0;
    cp_note("iAP2: link agreed, version %u, packets up to %u bytes%s", pn ? pl[0] : 0, pn >= 4 ? get16(pl + 2) : 0, h->no_acks ? ", no acknowledgements" : "");
    if (send_pkt(h, CTL_ACK, 0, NULL, 0) != 0) { free(h); return NULL; }  /* finish the handshake */
    return h;
}

int cp_iap2_send(struct cp_iap2 *h, uint8_t session, const uint8_t *payload, size_t len)
{
    if (!h || !len) return -1;
    if (send_pkt(h, CTL_ACK, session, payload, len) != 0) return -1;
    h->tx_seq++;
    return 0;
}

int cp_iap2_recv(struct cp_iap2 *h, uint8_t *session, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    if (!h) return -1;
    for (;;) {
        uint8_t ctl = 0, sess = 0;
        size_t pn = maxlen;
        int r = read_pkt(h, timeout_ms, &ctl, &sess, buf, &pn);
        if (r <= 0) return r;                  /* 0 timeout, <0 framing error */
        if (ctl & CTL_RST) { cp_note("iAP2: the iPhone reset the link"); return -1; }
        if (pn == 0) continue;                 /* a pure ACK: keep waiting for data */
        if (session) *session = sess;
        if (!h->no_acks) send_pkt(h, CTL_ACK, 0, NULL, 0);      /* acknowledge the data we received */
        return (int)pn;
    }
}

void cp_iap2_close(struct cp_iap2 *h) { free(h); }
