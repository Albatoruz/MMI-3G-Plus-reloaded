/* A pretend iPhone's iAP2 link layer, in-memory, for the PC test of cp_iap2. It answers our SYN
 * with SYN+ACK, acknowledges data, and echoes a data packet's payload back on the same session.
 * Frames packets exactly as cp_iap2 does (same SOP/length/checksums), so the test proves our
 * encoder/decoder and handshake are self-consistent. Thread-free: pumped on write/read. */
#include "cp_iap2.h"

#include <string.h>

enum { SOP0 = 0xFF, SOP1 = 0x5A };
enum { CTL_SYN = 0x80, CTL_ACK = 0x40, CTL_RST = 0x10 };
#define HDR 9
#define BUF (64 * 1024)

static struct {
    uint8_t h2p[BUF]; size_t h2p_len;
    uint8_t p2h[BUF]; size_t p2h_len, p2h_off;
    uint8_t seq, rxseq;
    int synced, greeted;
} F;

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint8_t cksum(const uint8_t *p, size_t n)
{ unsigned s = 0; size_t i; for (i = 0; i < n; i++) s += p[i]; return (uint8_t)((0x100 - (s & 0xFF)) & 0xFF); }

static void enqueue(uint8_t control, uint8_t ack, uint8_t session, const uint8_t *payload, size_t plen)
{
    uint8_t *p = F.p2h + F.p2h_len;
    size_t total = HDR + (plen ? plen + 1 : 0);
    if (F.p2h_len + total > BUF) return;
    p[0] = SOP0; p[1] = SOP1; put16(p + 2, (uint16_t)total);
    p[4] = control; p[5] = F.seq; p[6] = ack; p[7] = session;
    p[8] = cksum(p, 8);
    if (plen) { memcpy(p + 9, payload, plen); p[9 + plen] = cksum(payload, plen); }
    F.p2h_len += total;
}

static void pump(void)
{
    size_t i = 0;
    while (F.h2p_len - i >= 4) {
        const uint8_t *p = F.h2p + i;
        size_t total, pl;
        uint8_t control, session;
        if (p[0] == 0xFF && p[1] == 0x55) {          /* the greeting: a real phone wants it and sends its own */
            static const uint8_t mk[6] = { 0xFF, 0x55, 0x02, 0x00, 0xEE, 0x10 };
            if (F.h2p_len - i < 6) break;
            if (!memcmp(p, mk, 6)) { F.greeted = 1; memcpy(F.p2h + F.p2h_len, mk, 6); F.p2h_len += 6; }
            i += 6; continue;
        }
        if (!F.greeted) { i = F.h2p_len; break; }
        if (p[0] != SOP0 || p[1] != SOP1) { i = F.h2p_len; break; }
        total = get16(p + 2);
        if (total < HDR || i + total > F.h2p_len) break;
        control = p[4]; session = p[7];
        F.rxseq = p[5];
        pl = total > HDR ? total - HDR - 1 : 0;
        if (control & CTL_SYN) {
            uint8_t syn[16]; size_t n = 0;
            syn[n++] = 0x01; syn[n++] = 0x04; put16(syn + n, 2048); n += 2;
            put16(syn + n, 1000); n += 2; put16(syn + n, 100); n += 2; syn[n++] = 0x03; syn[n++] = 0x03;
            enqueue(CTL_SYN | CTL_ACK, (uint8_t)(F.rxseq + 1), 0, syn, n);
            F.seq++;
            F.synced = 1;
        } else if (pl && F.synced) {           /* data: echo the payload back on the same session */
            enqueue(CTL_ACK, F.rxseq, session, p + 9, pl);
            F.seq++;
        }
        i += total;
    }
    if (i) { memmove(F.h2p, F.h2p + i, F.h2p_len - i); F.h2p_len -= i; }
}

static int fake_write(void *ctx, const uint8_t *buf, size_t len)
{
    (void)ctx;
    if (F.h2p_len + len > BUF) return -1;
    memcpy(F.h2p + F.h2p_len, buf, len);
    F.h2p_len += len;
    pump();
    return 0;
}

static int fake_read(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    size_t n;
    (void)ctx; (void)timeout_ms;
    if (F.p2h_off == F.p2h_len) { F.p2h_off = F.p2h_len = 0; pump(); }
    if (F.p2h_off == F.p2h_len) return 0;
    n = F.p2h_len - F.p2h_off;
    if (n > maxlen) n = maxlen;
    memcpy(buf, F.p2h + F.p2h_off, n);
    F.p2h_off += n;
    return (int)n;
}

void cp_iap2_fake_io(struct cp_iap2_io *io)
{
    memset(&F, 0, sizeof F);
    io->write = fake_write;
    io->read = fake_read;
    io->ctx = 0;
}
