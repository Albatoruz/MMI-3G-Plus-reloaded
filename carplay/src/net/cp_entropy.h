/*
 * Randomness for the CarPlay crypto (pairing keys, TLS, MFi signing).
 *
 * On the MMI (QNX/SH4) there is no /dev/random, so cp_entropy() draws from Jitterentropy 3.7.0 with the
 * SH timer adapter — the same source Android Auto uses on this head unit. On the PC test build it uses a
 * weak timing-jitter fallback that is good enough to run the protocol offline but must NOT be relied on
 * for a car run (the car build selects jitterentropy automatically). cp_entropy has the mbed TLS
 * f_entropy shape; cp_rng has the f_rng shape and is backed by a CTR_DRBG seeded from cp_entropy.
 */
#ifndef CP_ENTROPY_H
#define CP_ENTROPY_H

#include <stddef.h>

/* mbed TLS entropy-callback shape: fill out[0..len), return 0 on success, <0 on failure. */
int cp_entropy(void *ctx, unsigned char *out, size_t len);

/* mbed TLS f_rng shape, backed by a lazily-seeded CTR_DRBG over cp_entropy. Thread-unused (single
 * stack). Returns 0 on success, <0 on failure. Pass as (cp_rng, NULL). */
int cp_rng(void *ctx, unsigned char *out, size_t len);

#endif /* CP_ENTROPY_H */
