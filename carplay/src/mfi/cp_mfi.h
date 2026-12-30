/*
 * MFi accessory identity for CarPlay: the certificate the iPhone asks for, and a signer
 * for the challenges it sends during iAP2 authentication and AirPlay /auth-setup.
 *
 * The "software" identity (protocol 3, P-256 ECDSA): a certificate.p7b (PKCS#7 bytes, sent
 * to the phone as-is) and identity.pk8 (the matching P-256 private key). This is the route
 * for a head unit with no Apple authentication chip. The identity itself is supplied by the
 * user and kept out of the repository; this code never embeds one.
 */
#ifndef CP_MFI_H
#define CP_MFI_H

#include <stddef.h>
#include <stdint.h>

struct cp_mfi {
    /* The certificate exactly as it goes on the wire (the PKCS#7 file, unparsed). */
    const uint8_t *certificate;
    size_t certificate_len;
    /* MFi authentication protocol major version. 3 = P-256 ECDSA. */
    int protocol_major;
    /* Signs a 32-byte digest as-is (no further hashing), writing raw r || s (64 bytes).
     * Returns 0 on success, non-zero on failure. */
    int (*sign)(struct cp_mfi *mfi, const uint8_t digest[32], uint8_t signature[64]);
};

/* rng has the mbed TLS f_rng shape, given here without pulling mbed TLS into this header:
 * the caller supplies randomness (the PC test a simple source, the MMI the jitter DRBG). */
typedef int (*cp_mfi_rng)(void *ctx, unsigned char *out, size_t len);

/* Loads certificate.p7b and identity.pk8 (an unencrypted PKCS#8 P-256 key) from a directory,
 * and checks the private key matches the public key inside the certificate. Returns NULL on
 * failure (missing files, wrong curve, or key/certificate mismatch). */
struct cp_mfi *cp_mfi_local_load(const char *directory, cp_mfi_rng rng, void *rng_ctx);
void cp_mfi_local_free(struct cp_mfi *mfi);

#endif /* CP_MFI_H */
