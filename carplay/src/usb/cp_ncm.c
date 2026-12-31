/* CDC-NCM (NTB-16) framing. See cp_ncm.h. Our own code. */
#include "cp_ncm.h"

#include <stdlib.h>
#include <string.h>

#define NTH_LEN 12
#define NDP_MIN 16            /* sig(4) len(2) next(2) + one entry(4) + terminator(4) */
#define NCM_BUF 4096          /* what we send */
#define NCM_RX 65536          /* a block is at most 65535 bytes */

/* NTB-16 is little-endian. */
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

struct cp_ncm {
    struct cp_ncm_io io;
    uint16_t seq;
    uint8_t rx[NCM_RX];
    size_t rxhave;
    int next;                 /* datagram of the first block to hand out next */
};

size_t cp_ncm_wrap(uint8_t *out, size_t cap, uint16_t seq, const uint8_t *frame, size_t flen) { return cp_ncm_wrap_try(out, cap, seq, frame, flen, 0); }

/* where the frame begins at try k: a multiple of 4, as the iPhone asks. Try 1 lies across two USB packets: that went
 * through in test11 after the plain one, the same again and one moved by 4 bytes had not. */
static size_t place(unsigned k, size_t flen)
{
    static const uint16_t PAD[8] = { 0, 0, 0, 36, 132, 0, 4, 260 }; size_t first = NTH_LEN + NDP_MIN, cut = 0;
    k &= 7;
    if (k == 1) cut = flen / 2; else if (k == 2) cut = flen / 3; else if (k == 5) cut = flen * 2 / 3;
    if (cut && cut < 512 - first) return (512 - cut) & ~(size_t)3;
    return first + PAD[k];
}
size_t cp_ncm_wrap_try(uint8_t *out, size_t cap, uint16_t seq, const uint8_t *frame, size_t flen, unsigned k)
{
    size_t dgram_off = place(k, flen);
    size_t total = dgram_off + flen;
    if (total % 512 == 0) total++;            /* a transfer that ends on a full packet would not end for the phone */
    if (!frame || flen == 0 || total > cap || total > 0xFFFF) return 0;
    memset(out + NTH_LEN + NDP_MIN, 0, dgram_off - NTH_LEN - NDP_MIN); out[total - 1] = 0;

    /* NTH16 */
    out[0] = 'N'; out[1] = 'C'; out[2] = 'M'; out[3] = 'H';
    put16(out + 4, NTH_LEN);                 /* wHeaderLength */
    put16(out + 6, seq);                     /* wSequence */
    put16(out + 8, (uint16_t)total);         /* wBlockLength */
    put16(out + 10, NTH_LEN);                /* wNdpIndex: NDP follows the NTH */

    /* NDP16 (one datagram + null terminator) */
    out[12] = 'N'; out[13] = 'C'; out[14] = 'M'; out[15] = '0';
    put16(out + 16, NDP_MIN);                /* wLength of this NDP */
    put16(out + 18, 0);                      /* wNextNdpIndex: none */
    put16(out + 20, (uint16_t)dgram_off);    /* wDatagramIndex[0] */
    put16(out + 22, (uint16_t)flen);         /* wDatagramLength[0] */
    put16(out + 24, 0); put16(out + 26, 0);  /* terminator */

    memcpy(out + dgram_off, frame, flen);
    return total;
}

int cp_ncm_unwrap(const uint8_t *ntb, size_t len, struct cp_ncm_dgram *out, int maxd)
{
    size_t total, ndp, ndp_len, off;
    int count = 0;
    if (len < NTH_LEN || memcmp(ntb, "NCMH", 4) != 0) return -1;
    total = get16(ntb + 8);
    if (total > len || total < NTH_LEN) return -1;
    ndp = get16(ntb + 10);
    if (ndp == 0) return 0;                  /* no datagrams */
    if (ndp + 8 > total || memcmp(ntb + ndp, "NCM0", 4) != 0) return -1;
    ndp_len = get16(ntb + ndp + 4);
    if (ndp_len < 8 || ndp + ndp_len > total) return -1;

    for (off = ndp + 8; off + 4 <= ndp + ndp_len; off += 4) {
        size_t di = get16(ntb + off);
        size_t dl = get16(ntb + off + 2);
        if (di == 0 && dl == 0) break;       /* terminator */
        if (dl == 0 || di + dl > total) return -1;
        if (count < maxd) { out[count].data = ntb + di; out[count].len = dl; }
        count++;
    }
    return count;
}

struct cp_ncm *cp_ncm_open(const struct cp_ncm_io *io)
{
    struct cp_ncm *n = calloc(1, sizeof *n);
    if (!n) return NULL;
    n->io = *io;
    return n;
}

int cp_ncm_send_frame(struct cp_ncm *n, const uint8_t *frame, size_t len)
{
    uint8_t ntb[NCM_BUF];
    size_t t;
    unsigned k = 0;
    int rc;
    if (!n) return -1;
    do {
        t = cp_ncm_wrap_try(ntb, sizeof ntb, n->seq, frame, len, k++);
        if (!t) return -1;
    } while ((rc = n->io.write(n->io.ctx, ntb, t)) == 1);
    n->seq++;
    return rc == 0 ? 0 : -1;
}

int cp_ncm_recv_frame(struct cp_ncm *n, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    struct cp_ncm_dgram d[64];
    size_t total, copy;
    int nd;
    if (!n) return -1;

    /* assemble one whole NTB (bulk reads may split it) */
    while (n->rxhave < NTH_LEN) {
        int r = n->io.read(n->io.ctx, n->rx + n->rxhave, sizeof n->rx - n->rxhave, timeout_ms);
        if (r <= 0) return r < 0 ? -1 : 0;
        n->rxhave += (size_t)r;
    }
    if (memcmp(n->rx, "NCMH", 4) != 0) { n->rxhave = 0; return -1; }
    total = get16(n->rx + 8);
    if (total < NTH_LEN || total > sizeof n->rx) { n->rxhave = 0; return -1; }
    while (n->rxhave < total) {
        int r = n->io.read(n->io.ctx, n->rx + n->rxhave, sizeof n->rx - n->rxhave, timeout_ms);
        if (r <= 0) return r < 0 ? -1 : 0;
        n->rxhave += (size_t)r;
    }

    nd = cp_ncm_unwrap(n->rx, total, d, 64);
    if (nd > 64) nd = 64;
    copy = 0;
    if (nd > n->next) {
        copy = d[n->next].len;
        if (copy > maxlen) copy = maxlen;
        memcpy(buf, d[n->next].data, copy);
        if (++n->next < nd) return (int)copy;    /* more in this block: keep it */
    }
    n->next = 0;
    memmove(n->rx, n->rx + total, n->rxhave - total);
    n->rxhave -= total;
    return nd > 0 ? (int)copy : (nd == 0 ? 0 : -1);
}

void cp_ncm_close(struct cp_ncm *n) { free(n); }
