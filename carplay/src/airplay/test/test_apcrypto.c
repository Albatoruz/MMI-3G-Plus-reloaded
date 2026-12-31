/* cp_apcrypto against answers from other implementations (vectors.py) and RFC 8032's first example. */
#include "../cp_apcrypto.h"
#include "vectors.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
static int bad; static void ok(const char *w, int y) { printf("  %-52s %s\n", w, y ? "ok" : "FAIL"); if (!y) bad++; }
int main(void)
{
    struct ap_srp s; struct ap_tlv t; uint8_t o[600], q[600], n[12], m[600]; int i; clock_t c, c0 = clock();
    static const uint8_t seed[32] = { 0x9d,0x61,0xb1,0x9d,0xef,0xfd,0x5a,0x60,0xba,0x84,0x4a,0xf4,0x92,0xec,0x2c,0xc4,0x44,0x49,0xc5,0x69,0x7b,0x32,0x69,0x19,0x70,0x3b,0xac,0x03,0x1c,0xae,0x7f,0x60 };
    static const uint8_t pub[8] = { 0xd7,0x5a,0x98,0x01,0x82,0xb1,0x0a,0xb7 };
    ok("Ed25519: RFC 8032 key", !ap_ed25519_public(o, seed) && !memcmp(o, pub, 8));
    c = clock(); ok("Ed25519: key and signature", !ap_ed25519_public(o, e_seed) && !memcmp(o, e_pub, 32) && !ap_ed25519_sign(q, e_seed, e_pub, e_msg, sizeof e_msg) && !memcmp(q, e_sig, 64)); printf("  (%ld ms)\n", (long)(clock() - c) * 1000 / CLOCKS_PER_SEC);
    memcpy(q, e_sig, 64); memcpy(m, e_msg, sizeof e_msg); ok("Ed25519: right one accepted", !ap_ed25519_verify(q, e_pub, m, sizeof e_msg)); m[3] ^= 1; ok("Ed25519: changed message refused", ap_ed25519_verify(q, e_pub, m, sizeof e_msg)); m[3] ^= 1; q[40] ^= 1; ok("Ed25519: changed signature refused", ap_ed25519_verify(q, e_pub, m, sizeof e_msg));
    ok("X25519", !ap_x25519(o, x_s, x_p) && !memcmp(o, x_o, 32)); memset(q, 0, 32); ok("X25519: zero key refused", ap_x25519(o, x_s, q));
    ap_nonce_text(n, "PS-Msg05"); ok("ChaCha20-Poly1305: seal", !ap_seal(c_k, n, c_aad, 5, c_t, 200, o) && !memcmp(o, c_o, 216)); ok("  open", !ap_open(c_k, n, c_aad, 5, o, 216, o) && !memcmp(o, c_t, 200));
    memcpy(o, c_o, 216); o[9] ^= 4; ok("  damaged one refused", ap_open(c_k, n, c_aad, 5, o, 216, q));
    ok("  the fast one refuses it too", ap_open_big(c_k, n, c_aad, 5, o, 216, q));
    { static uint32_t A[5000], B[5000]; uint8_t *x = (uint8_t *)A, *y = (uint8_t *)B; size_t l; int good = 1, i, at; for (i = 0; i < 19000; i++) x[i] = (uint8_t)(i * 7 + (i >> 5));
      for (l = 0; l < 18000; l = l < 200 ? l + 1 : l * 2 - 77) for (at = 0; at < 2; at++) {
          if (ap_seal(c_k, n, c_t, l % 131, x + at, l, y + at) || ap_open_big(c_k, n, c_t, l % 131, y + at, l + 16, y + at) || memcmp(x + at, y + at, l)) good = 0; }
      ok("  the fast one gives the same at every length", good); } ok("HKDF", !ap_hkdf(c_k, 32, "Control-Salt", "Control-Read-Encryption-Key", o) && !memcmp(o, h_o, 32));
    ok("SRP: our half", !ap_srp_start(&s, "Pair-Setup", "3939", s_salt, s_b) && !memcmp(s.B, s_B, 384)); ok("SRP: the phone's proof, our answer, the key", !ap_srp_check(&s, "Pair-Setup", s_A, 384, s_M1, 64, o) && !memcmp(o, s_M2, 64) && !memcmp(s.K, s_K, 64));
    memcpy(q, s_M1, 64); q[0] ^= 1; ok("SRP: wrong proof refused", ap_srp_check(&s, "Pair-Setup", s_A, 384, q, 64, o)); memset(q, 0, 384); ok("SRP: key 0 refused", ap_srp_check(&s, "Pair-Setup", q, 384, s_M1, 64, o));
    t.n = 0; for (i = 0; i < 510; i++) m[i] = (uint8_t)i; ap_tlv_put(&t, 3, m, 510); ap_tlv_put(&t, 6, "\1", 1); ok("TLV: long value in pieces", t.n == 517); ok("  back again", ap_tlv_get(t.b, t.n, 3, q, 600) == 510 && !memcmp(q, m, 510) && ap_tlv_get(t.b, t.n, 6, q, 1) == 1 && ap_tlv_get(t.b, t.n, 9, q, 9) == -1 && ap_tlv_get(t.b, t.n - 1, 6, q, 9) == -1);
    printf("TIME: %ld ms\n", (long)(clock() - c0) * 1000 / CLOCKS_PER_SEC); printf("RESULT: %s\n", bad ? "FAIL" : "PASS"); return bad != 0;
}
