/*
 * FairPlay /fp-setup framing + provider dispatch. See cp_fairplay.h.
 * Framing only — no Apple FairPlay key material is present in this file. Our own code.
 */
#include "cp_fairplay.h"

#include <string.h>

/* The real phase-1 reply is 142 bytes and the phase-2 reply is 32 bytes; the stub matches those sizes. */
#define FP_PHASE1_REPLY 142
#define FP_PHASE2_REPLY 32

enum cp_fp_phase cp_fp_classify(const uint8_t *body, size_t len)
{
    if (!body || len < 16) return CP_FP_BAD;
    if (memcmp(body, "FPLY", 4) != 0) return CP_FP_BAD;
    /* Apple's phase-1 setup messages are 16 bytes; the phase-2 message is much longer (~164). */
    if (len <= 16) return CP_FP_PHASE1;
    return CP_FP_PHASE2;
}

int cp_fp_handle(const struct cp_fp_provider *p, const uint8_t *body, size_t len,
                 uint8_t *out, size_t outcap, size_t *outlen)
{
    enum cp_fp_phase ph = cp_fp_classify(body, len);
    if (!p) return -1;
    switch (ph) {
    case CP_FP_PHASE1:
        if (!p->setup1) return -1;
        return p->setup1(p->ctx, body, len, out, outcap, outlen);
    case CP_FP_PHASE2:
        if (!p->setup2) return -1;
        return p->setup2(p->ctx, body, len, out, outcap, outlen);
    default:
        return -1;
    }
}

/* ---- test-only stub (NOT FairPlay) ---- */

static int stub1(void *ctx, const uint8_t *req, size_t len, uint8_t *out, size_t outcap, size_t *outlen)
{
    size_t i;
    (void)ctx; (void)len;
    if (outcap < FP_PHASE1_REPLY) return -1;
    for (i = 0; i < FP_PHASE1_REPLY; i++) out[i] = (uint8_t)(0xA0 ^ req[i % 16] ^ (uint8_t)i);
    *outlen = FP_PHASE1_REPLY;
    return 0;
}

static int stub2(void *ctx, const uint8_t *req, size_t len, uint8_t *out, size_t outcap, size_t *outlen)
{
    size_t i;
    (void)ctx;
    if (outcap < FP_PHASE2_REPLY) return -1;
    for (i = 0; i < FP_PHASE2_REPLY; i++) out[i] = (uint8_t)(req[(len - FP_PHASE2_REPLY + i) % len] ^ 0x5A);
    *outlen = FP_PHASE2_REPLY;
    return 0;
}

const struct cp_fp_provider *cp_fp_stub(void)
{
    static const struct cp_fp_provider stub = { stub1, stub2, 0 };
    return &stub;
}
