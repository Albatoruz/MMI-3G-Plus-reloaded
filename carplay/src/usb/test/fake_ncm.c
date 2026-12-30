/* A pretend NCM peer for the PC test of cp_ncm: it echoes whole NTBs back (so a frame we send
 * comes back as a frame). In-memory, thread-free, pumped on write/read. */
#include "cp_ncm.h"

#include <string.h>

#define BUF (32 * 1024)

static struct {
    uint8_t h2p[BUF]; size_t h2p_len;
    uint8_t p2h[BUF]; size_t p2h_len, p2h_off;
} N;

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static void pump(void)
{
    size_t i = 0;
    while (N.h2p_len - i >= 12) {
        const uint8_t *p = N.h2p + i;
        size_t total;
        if (memcmp(p, "NCMH", 4) != 0) { i = N.h2p_len; break; }
        total = get16(p + 8);
        if (total < 12 || i + total > N.h2p_len) break;
        if (N.p2h_len + total <= BUF) { memcpy(N.p2h + N.p2h_len, p, total); N.p2h_len += total; }
        i += total;
    }
    if (i) { memmove(N.h2p, N.h2p + i, N.h2p_len - i); N.h2p_len -= i; }
}

static int fake_write(void *ctx, const uint8_t *buf, size_t len)
{
    (void)ctx;
    if (N.h2p_len + len > BUF) return -1;
    memcpy(N.h2p + N.h2p_len, buf, len);
    N.h2p_len += len;
    pump();
    return 0;
}

static int fake_read(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    size_t n;
    (void)ctx; (void)timeout_ms;
    if (N.p2h_off == N.p2h_len) { N.p2h_off = N.p2h_len = 0; pump(); }
    if (N.p2h_off == N.p2h_len) return 0;
    n = N.p2h_len - N.p2h_off;
    if (n > maxlen) n = maxlen;
    memcpy(buf, N.p2h + N.p2h_off, n);
    N.p2h_off += n;
    return (int)n;
}

void cp_ncm_fake_io(struct cp_ncm_io *io)
{
    memset(&N, 0, sizeof N);
    io->write = fake_write;
    io->read = fake_read;
    io->ctx = 0;
}
