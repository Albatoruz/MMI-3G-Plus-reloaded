/* The cryptography of AirPlay pairing: HKDF-SHA-512, ChaCha20-Poly1305, X25519, Ed25519, SRP-6a (3072 bits) and TLV8 lists.
 * Own code from the public documents (RFC 5054, 5869, 7748, 8032, 8439, and HomeKit's published accessory protocol); hashes, AEAD, big
 * numbers and the X25519 curve are mbed TLS. Ed25519 is written on its big numbers: slow (tenths of a second on the MMI), and
 * not hardened against someone measuring its timing, which nobody can over this cable. Returns 0 = ok, -1 = wrong or failed. */
#ifndef CP_APCRYPTO_H
#define CP_APCRYPTO_H
#include <stddef.h>
#include <stdint.h>
int ap_hkdf(const uint8_t *key, size_t klen, const char *salt, const char *info, uint8_t out[32]);
int ap_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t alen, const uint8_t *in, size_t n, uint8_t *out);   /* out: n + 16 */
int ap_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t alen, const uint8_t *in, size_t n, uint8_t *out);
/* the same, faster, for pictures */
int ap_open_big(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t al, const uint8_t *in, size_t n, uint8_t *out);   /* n with the tag; out: n - 16 */
void ap_nonce_count(uint8_t nonce[12], uint64_t n);
void ap_nonce_text(uint8_t nonce[12], const char *eight);
int ap_x25519(uint8_t out[32], const uint8_t secret[32], const uint8_t point[32]);     /* point 0 = the base point */
int ap_ed25519_public(uint8_t pub[32], const uint8_t seed[32]);
int ap_ed25519_sign(uint8_t sig[64], const uint8_t seed[32], const uint8_t pub[32], const uint8_t *m, size_t n);
int ap_ed25519_verify(const uint8_t sig[64], const uint8_t pub[32], const uint8_t *m, size_t n);
int ap_random(uint8_t *out, size_t n);
/* SRP, the car's side */
struct ap_srp { uint8_t salt[16], b[32], v[384], B[384], K[64]; };
int ap_srp_start(struct ap_srp *s, const char *user, const char *code, const uint8_t *salt, const uint8_t *b);       /* 0, 0: random */
int ap_srp_check(struct ap_srp *s, const char *user, const uint8_t *A, size_t alen, const uint8_t *proof, size_t plen, uint8_t answer[64]);
/* TLV8 */
struct ap_tlv { uint8_t b[1400]; size_t n; };
int ap_tlv_put(struct ap_tlv *t, int type, const void *v, size_t n);
int ap_tlv_get(const uint8_t *b, size_t n, int type, uint8_t *out, size_t cap);           /* length, -1 = not there or too long */
#endif
