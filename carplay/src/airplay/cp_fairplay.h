/*
 * FairPlay /fp-setup — the AirPlay content-protection (DRM) gate.
 *
 * The iPhone will not stream until the receiver answers a short two-phase exchange on POST /fp-setup:
 *   phase 1  — iPhone sends a 16-byte "FPLY" message; receiver returns a fixed-size reply.
 *   phase 2  — iPhone sends a ~164-byte message; receiver returns a 32-byte reply derived from it.
 * This module parses that framing and routes each phase to a *provider*. The actual FairPlay transform
 * (Apple's reverse-engineered key schedule) is deliberately NOT built in: it is a swappable backend, the
 * same way the Apple MFi identity in Certs/ is user-supplied and kept out of the tree. See PLAN "DRM gate".
 *
 * A built-in stub provider lets us test the control flow off the car; it does not implement FairPlay.
 * Our own code (framing only); no third-party FairPlay key material here.
 */
#ifndef CP_FAIRPLAY_H
#define CP_FAIRPLAY_H

#include <stddef.h>
#include <stdint.h>

enum cp_fp_phase { CP_FP_BAD = 0, CP_FP_PHASE1, CP_FP_PHASE2 };

/* Classify an /fp-setup request body by its "FPLY" header and length. */
enum cp_fp_phase cp_fp_classify(const uint8_t *body, size_t len);

/*
 * A FairPlay backend. Each call takes the request body and writes the reply into out (<= outcap),
 * setting *outlen. Returns 0 on success, <0 on error. The real implementation performs Apple's
 * FairPlay math; a backend that lacks it returns <0 so the handler can answer "not implemented".
 */
struct cp_fp_provider {
    int (*setup1)(void *ctx, const uint8_t *req, size_t len, uint8_t *out, size_t outcap, size_t *outlen);
    int (*setup2)(void *ctx, const uint8_t *req, size_t len, uint8_t *out, size_t outcap, size_t *outlen);
    void *ctx;
};

/* Validate + classify the body and dispatch to the provider. Returns 0 and fills out/outlen on success. */
int cp_fp_handle(const struct cp_fp_provider *p, const uint8_t *body, size_t len,
                 uint8_t *out, size_t outcap, size_t *outlen);

/*
 * Test-only stub provider. It returns correctly-sized, deterministic placeholder bytes so the /fp-setup
 * control flow can be exercised without a car and without any FairPlay key material. A real iPhone will
 * reject these bytes — this is for wiring tests, never for a car run. Swap in a real provider for that.
 */
const struct cp_fp_provider *cp_fp_stub(void);

#endif /* CP_FAIRPLAY_H */
