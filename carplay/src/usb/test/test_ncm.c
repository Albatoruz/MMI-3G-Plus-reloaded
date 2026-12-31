/*
 * Offline test for CDC-NCM framing (cp_ncm): first the codec directly (wrap a frame, unwrap it,
 * compare), then a frame round-trip over a fake NCM peer that echoes whole NTBs. Proves our NTB-16
 * encode/decode and the send/receive path are self-consistent; the exact behaviour on the iPhone's
 * NCM interface is confirmed on the car. Exits 0 only on success.
 */
#include "cp_ncm.h"

#include <stdio.h>
#include <string.h>

void cp_ncm_fake_io(struct cp_ncm_io *io);

int main(void)
{
    static const uint8_t frame[] = {
        0x33, 0x33, 0x00, 0x00, 0x00, 0x01,     /* dst MAC (IPv6 multicast) */
        0x02, 0x00, 0x00, 0x11, 0x22, 0x33,     /* src MAC */
        0x86, 0xDD,                             /* EtherType IPv6 */
        0x60, 0x00, 0x00, 0x00, 0x00, 0x08, 0x3A, 0xFF /* a little IPv6 header start */
    };
    uint8_t ntb[256], out[256];
    struct cp_ncm_dgram d[4];
    struct cp_ncm_io io;
    struct cp_ncm *n;
    size_t t;
    int nd, r, fails = 0;

    printf("== CDC-NCM (NTB-16) framing\n");

    /* 1. codec: wrap then unwrap */
    t = cp_ncm_wrap(ntb, sizeof ntb, 1, frame, sizeof frame);
    if (!t) { printf("  wrap FAILED\n"); return 1; }
    nd = cp_ncm_unwrap(ntb, t, d, 4);
    if (nd != 1 || d[0].len != sizeof frame || memcmp(d[0].data, frame, sizeof frame)) {
        printf("  codec round-trip FAILED (nd=%d)\n", nd); fails++;
    } else {
        printf("  codec: wrapped %zu-byte frame into a %zu-byte NTB and recovered it\n", sizeof frame, t);
    }

    {   /* every shape a repeated frame can take: same frame inside, at a multiple of 4, never ending on a full packet */
        static uint8_t f[1514], b[2100]; unsigned k; size_t l, i; int bad = 0;
        for (i = 0; i < sizeof f; i++) f[i] = (uint8_t)(i * 5 + 1);
        for (l = 60; l <= sizeof f; l++) for (k = 0; k < 9; k++) {
            t = cp_ncm_wrap_try(b, sizeof b, 7, f, l, k);
            if (!t || t % 512 == 0 || cp_ncm_unwrap(b, t, d, 4) != 1 || d[0].len != l || (d[0].data - b) % 4 || memcmp(d[0].data, f, l)) bad++;
        }
        printf("  repeated frames in other shapes: %s\n", bad ? "FAILED" : "ok"); fails += bad != 0;
    }

    /* 2. send/receive over a fake peer */
    cp_ncm_fake_io(&io);
    n = cp_ncm_open(&io);
    if (!n) { printf("  open FAILED\n"); return 1; }
    if (cp_ncm_send_frame(n, frame, sizeof frame) != 0) { printf("  send FAILED\n"); fails++; }
    r = cp_ncm_recv_frame(n, out, sizeof out, 500);
    if (r != (int)sizeof frame || memcmp(out, frame, sizeof frame)) { printf("  frame round-trip FAILED (r=%d)\n", r); fails++; }
    else printf("  transport: frame survived a round-trip through NCM\n");
    {   /* one block with three frames, as a phone sends them: none may be lost */
        uint8_t b[200] = { 'N','C','M','H', 12,0, 0,0, 160,0, 12,0, 'N','C','M','0', 24,0, 0,0, 40,0,30,0, 72,0,40,0, 116,0,44,0 };
        int k, want[3] = { 30, 40, 44 };
        memset(b + 40, 1, 30); memset(b + 72, 2, 40); memset(b + 116, 3, 44);
        io.write(io.ctx, b, 160);
        for (k = 0; k < 3; k++) { r = cp_ncm_recv_frame(n, out, sizeof out, 500); if (r != want[k] || out[0] != k + 1 || out[r - 1] != k + 1) { printf("  frame %d of a block FAILED (%d)\n", k, r); fails++; } }
        if (!fails) printf("  three frames in one block: all delivered\n");
        if (cp_ncm_wrap(out, sizeof out, 1, frame, 4) != 32) fails++;
    }
    cp_ncm_close(n);

    printf("RESULT: %s\n", fails ? "FAIL" :
           "PASS (NCM frames IP over USB; lwIP + AirPlay ride on top next)");
    return fails ? 1 : 0;
}
