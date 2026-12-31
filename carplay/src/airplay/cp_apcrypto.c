#include "cp_apcrypto.h"
#include "cp_entropy.h"
#include <string.h>
#include "mbedtls/md.h"
#include "mbedtls/sha512.h"
#include "mbedtls/bignum.h"
#include "mbedtls/ecp.h"
#include "mbedtls/chachapoly.h"
#include "mbedtls/poly1305.h"
#define T(x) do { if ((r = (x)) != 0) goto out; } while (0)

int ap_random(uint8_t *o, size_t n) { return cp_rng(0, o, n) ? -1 : 0; }
/* SHA-512 over up to six pieces */
struct part { const void *p; size_t n; };
static int sha(uint8_t out[64], const struct part *p, int k)
{
    mbedtls_sha512_context c; int r; mbedtls_sha512_init(&c);
    r = mbedtls_sha512_starts(&c, 0); for (; !r && k; k--, p++) r = mbedtls_sha512_update(&c, p->p, p->n);
    if (!r) r = mbedtls_sha512_finish(&c, out); mbedtls_sha512_free(&c); return r ? -1 : 0;
}
int ap_hkdf(const uint8_t *key, size_t klen, const char *salt, const char *info, uint8_t out[32])
{
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA512); uint8_t prk[64], t[64], b[96]; size_t n = strlen(info);
    if (!md || n + 1 > sizeof b || mbedtls_md_hmac(md, (const uint8_t *)salt, strlen(salt), key, klen, prk)) return -1;
    memcpy(b, info, n); b[n] = 1; if (mbedtls_md_hmac(md, prk, 64, b, n + 1, t)) return -1;
    memcpy(out, t, 32); return 0;
}
void ap_nonce_count(uint8_t o[12], uint64_t n) { int i; memset(o, 0, 12); for (i = 0; i < 8; i++) o[4 + i] = (uint8_t)(n >> (8 * i)); }
void ap_nonce_text(uint8_t o[12], const char *s) { memset(o, 0, 4); memcpy(o + 4, s, 8); }
int ap_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t al, const uint8_t *in, size_t n, uint8_t *out)
{
    mbedtls_chachapoly_context c; uint8_t tag[16]; int r; mbedtls_chachapoly_init(&c);
    r = mbedtls_chachapoly_setkey(&c, key) || mbedtls_chachapoly_encrypt_and_tag(&c, n, nonce, aad, al, in, out, tag);
    mbedtls_chachapoly_free(&c); if (!r) memcpy(out + n, tag, 16); return r ? -1 : 0;
}
/* ChaCha20 (RFC 8439, 2.3) with all sixteen numbers in variables: mbed TLS goes through memory for every step, and the pictures are half a
 * megabyte a second on a processor that is full. n is the first block's number. */
#define ROT(v, k) ((v) << (k) | (v) >> (32 - (k)))
#define QR(a, b, c, d) a += b; d ^= a; d = ROT(d, 16); c += d; b ^= c; b = ROT(b, 12); a += b; d ^= a; d = ROT(d, 8); c += d; b ^= c; b = ROT(b, 7);
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }
static void chacha(const uint8_t key[32], const uint8_t nonce[12], uint32_t n, const uint8_t *in, size_t len, uint8_t *out)
{
    uint32_t s[16], k[16]; int i; s[0] = 0x61707865; s[1] = 0x3320646e; s[2] = 0x79622d32; s[3] = 0x6b206574;
    for (i = 0; i < 8; i++) s[4 + i] = rd32(key + 4 * i);
    s[12] = n; for (i = 0; i < 3; i++) s[13 + i] = rd32(nonce + 4 * i);
    for (; len; s[12]++) {
        uint32_t a = s[0], b = s[1], c = s[2], d = s[3], e = s[4], f = s[5], g = s[6], h = s[7], j = s[8], l = s[9], m = s[10], o = s[11], p = s[12], q = s[13], r = s[14], t = s[15];
        size_t w = len < 64 ? len : 64, x;
        for (i = 0; i < 10; i++) { QR(a, e, j, p) QR(b, f, l, q) QR(c, g, m, r) QR(d, h, o, t) QR(a, f, m, t) QR(b, g, o, p) QR(c, h, j, q) QR(d, e, l, r) }
        k[0] = a + s[0]; k[1] = b + s[1]; k[2] = c + s[2]; k[3] = d + s[3]; k[4] = e + s[4]; k[5] = f + s[5]; k[6] = g + s[6]; k[7] = h + s[7];
        k[8] = j + s[8]; k[9] = l + s[9]; k[10] = m + s[10]; k[11] = o + s[11]; k[12] = p + s[12]; k[13] = q + s[13]; k[14] = r + s[14]; k[15] = t + s[15];
        if (w == 64 && !(((size_t)in | (size_t)out) & 3) && *(const uint8_t *)&(const uint32_t){ 1 }) { const uint32_t *I = (const uint32_t *)(const void *)in; uint32_t *O = (uint32_t *)(void *)out; for (i = 0; i < 16; i++) O[i] = I[i] ^ k[i]; }
        else for (x = 0; x < w; x++) out[x] = (uint8_t)(in[x] ^ k[x >> 2] >> (8 * (x & 3)));
        in += w; out += w; len -= w;
    }
}
int ap_open_big(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t al, const uint8_t *in, size_t n, uint8_t *out)
{
    static const uint8_t zero[64]; uint8_t pk[64], tag[16], len[16], bad = 0; mbedtls_poly1305_context c; int r, i;
    if (n < 16) return -1; n -= 16;
    chacha(key, nonce, 0, zero, 64, pk); memset(len, 0, 16);
    for (i = 0; i < 4; i++) { len[i] = (uint8_t)(al >> (8 * i)); len[8 + i] = (uint8_t)(n >> (8 * i)); }
    mbedtls_poly1305_init(&c); r = mbedtls_poly1305_starts(&c, pk) || mbedtls_poly1305_update(&c, aad, al) || mbedtls_poly1305_update(&c, zero, (16 - al % 16) % 16)
        || mbedtls_poly1305_update(&c, in, n) || mbedtls_poly1305_update(&c, zero, (16 - n % 16) % 16) || mbedtls_poly1305_update(&c, len, 16) || mbedtls_poly1305_finish(&c, tag);
    mbedtls_poly1305_free(&c); if (r) return -1;
    for (i = 0; i < 16; i++) bad |= (uint8_t)(tag[i] ^ in[n + i]);
    if (bad) return -1;
    chacha(key, nonce, 1, in, n, out); return 0;
}
int ap_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t al, const uint8_t *in, size_t n, uint8_t *out)
{
    mbedtls_chachapoly_context c; uint8_t tag[16]; int r; if (n < 16) return -1; memcpy(tag, in + n - 16, 16); mbedtls_chachapoly_init(&c);
    r = mbedtls_chachapoly_setkey(&c, key) || mbedtls_chachapoly_auth_decrypt(&c, n - 16, nonce, aad, al, tag, in, out);
    mbedtls_chachapoly_free(&c); return r ? -1 : 0;
}

/* ---- X25519 ---- */
int ap_x25519(uint8_t out[32], const uint8_t secret[32], const uint8_t point[32])
{
    static const uint8_t base[32] = { 9 }; mbedtls_ecp_group g; mbedtls_ecp_point P, Q; mbedtls_mpi d; uint8_t s[32], p[32], bad = 0; size_t n; int r, i;
    mbedtls_ecp_group_init(&g); mbedtls_ecp_point_init(&P); mbedtls_ecp_point_init(&Q); mbedtls_mpi_init(&d);
    memcpy(s, secret, 32); s[0] &= 248; s[31] = (uint8_t)((s[31] & 127) | 64); memcpy(p, point ? point : base, 32); p[31] &= 127;
    T(mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_CURVE25519)); T(mbedtls_mpi_read_binary_le(&d, s, 32)); T(mbedtls_ecp_point_read_binary(&g, &P, p, 32));
    T(mbedtls_ecp_mul(&g, &Q, &d, &P, cp_rng, 0)); T(mbedtls_ecp_point_write_binary(&g, &Q, MBEDTLS_ECP_PF_UNCOMPRESSED, &n, out, 32));
    for (i = 0; i < 32; i++) bad |= out[i]; if (!bad) r = -1;           /* RFC 7748: all zero is refused */
out: mbedtls_ecp_group_free(&g); mbedtls_ecp_point_free(&P); mbedtls_ecp_point_free(&Q); mbedtls_mpi_free(&d); return r ? -1 : 0;
}

/* ---- Ed25519 (RFC 8032, 5.1): points as X, Y, Z, T with x = X/Z, y = Y/Z, xy = T/Z ---- */
typedef mbedtls_mpi mp;
typedef struct { mp v[4]; } pt;
static struct { int ok; mp p, L, d2, d, i; pt B; } E;
static void pt_init(pt *a) { int k; for (k = 0; k < 4; k++) mbedtls_mpi_init(&a->v[k]); }
static void pt_free(pt *a) { int k; for (k = 0; k < 4; k++) mbedtls_mpi_free(&a->v[k]); }
static int mul(mp *o, const mp *a, const mp *b)       /* mod 2^255 - 19, by folding the upper half */
{
    int r; mp h; mbedtls_mpi_init(&h);
    T(mbedtls_mpi_mul_mpi(o, a, b));
    while (mbedtls_mpi_bitlen(o) > 255) { T(mbedtls_mpi_copy(&h, o)); T(mbedtls_mpi_shift_r(&h, 255)); { mp q; mbedtls_mpi_init(&q); r = mbedtls_mpi_mul_mpi(&q, &h, &E.p); if (!r) r = mbedtls_mpi_sub_mpi(o, o, &q); mbedtls_mpi_free(&q); if (r) goto out; } }
    if (mbedtls_mpi_cmp_mpi(o, &E.p) >= 0) T(mbedtls_mpi_sub_mpi(o, o, &E.p));
out: mbedtls_mpi_free(&h); return r;
}
static int add(mp *o, const mp *a, const mp *b) { int r = mbedtls_mpi_add_mpi(o, a, b); if (!r && mbedtls_mpi_cmp_mpi(o, &E.p) >= 0) r = mbedtls_mpi_sub_mpi(o, o, &E.p); return r; }
static int sub(mp *o, const mp *a, const mp *b) { int r = mbedtls_mpi_sub_mpi(o, a, b); if (!r && mbedtls_mpi_cmp_int(o, 0) < 0) r = mbedtls_mpi_add_mpi(o, o, &E.p); return r; }
static int pt_add(pt *o, const pt *a, const pt *b)    /* complete: also doubles */
{
    mp A, B, C, D, F, G, H, I, t, u; mp *all[10]; int r, k; all[0] = &A; all[1] = &B; all[2] = &C; all[3] = &D; all[4] = &F; all[5] = &G; all[6] = &H; all[7] = &I; all[8] = &t; all[9] = &u;
    for (k = 0; k < 10; k++) mbedtls_mpi_init(all[k]);
    T(sub(&t, &a->v[1], &a->v[0])); T(sub(&u, &b->v[1], &b->v[0])); T(mul(&A, &t, &u));
    T(add(&t, &a->v[1], &a->v[0])); T(add(&u, &b->v[1], &b->v[0])); T(mul(&B, &t, &u));
    T(mul(&t, &a->v[3], &E.d2)); T(mul(&C, &t, &b->v[3])); T(mul(&t, &a->v[2], &b->v[2])); T(add(&D, &t, &t));
    T(sub(&I, &B, &A)); T(sub(&F, &D, &C)); T(add(&G, &D, &C)); T(add(&H, &B, &A));
    T(mul(&o->v[0], &I, &F)); T(mul(&o->v[1], &G, &H)); T(mul(&o->v[2], &F, &G)); T(mul(&o->v[3], &I, &H));
out: for (k = 0; k < 10; k++) mbedtls_mpi_free(all[k]); return r;
}
static int pt_mul(pt *o, const mp *s, const pt *P)
{
    int r = 0, i; pt R; pt_init(&R);
    T(mbedtls_mpi_lset(&R.v[1], 1)); T(mbedtls_mpi_lset(&R.v[2], 1));
    for (i = (int)mbedtls_mpi_bitlen(s) - 1; i >= 0; i--) { T(pt_add(&R, &R, &R)); if (mbedtls_mpi_get_bit(s, (size_t)i)) T(pt_add(&R, &R, P)); }
    for (i = 0; i < 4; i++) T(mbedtls_mpi_copy(&o->v[i], &R.v[i]));
out: pt_free(&R); return r;
}
static int pt_pack(uint8_t out[32], const pt *a)
{
    mp z, x, y; int r; mbedtls_mpi_init(&z); mbedtls_mpi_init(&x); mbedtls_mpi_init(&y);
    T(mbedtls_mpi_inv_mod(&z, &a->v[2], &E.p)); T(mul(&x, &a->v[0], &z)); T(mul(&y, &a->v[1], &z));
    T(mbedtls_mpi_write_binary_le(&y, out, 32)); out[31] |= (uint8_t)(mbedtls_mpi_get_bit(&x, 0) << 7);
out: mbedtls_mpi_free(&z); mbedtls_mpi_free(&x); mbedtls_mpi_free(&y); return r;
}
/* the point with this y; x from x^2 = (y^2 - 1) / (d y^2 + 1) */
static int pt_unpack(pt *o, const uint8_t in[32])
{
    uint8_t b[32]; int r, sign = in[31] >> 7; mp u, v, e, one, t, x; mbedtls_mpi_init(&u); mbedtls_mpi_init(&v); mbedtls_mpi_init(&e); mbedtls_mpi_init(&one); mbedtls_mpi_init(&t); mbedtls_mpi_init(&x);
    memcpy(b, in, 32); b[31] &= 127; T(mbedtls_mpi_read_binary_le(&o->v[1], b, 32)); if (mbedtls_mpi_cmp_mpi(&o->v[1], &E.p) >= 0) { r = -1; goto out; }
    T(mbedtls_mpi_lset(&one, 1)); T(mul(&t, &o->v[1], &o->v[1])); T(sub(&u, &t, &one)); T(mul(&v, &t, &E.d)); T(add(&v, &v, &one));
    T(mbedtls_mpi_inv_mod(&t, &v, &E.p)); T(mul(&u, &u, &t));                                     /* u = x^2 */
    T(mbedtls_mpi_add_int(&e, &E.p, 3)); T(mbedtls_mpi_shift_r(&e, 3)); T(mbedtls_mpi_exp_mod(&x, &u, &e, &E.p, 0));
    T(mul(&t, &x, &x)); if (mbedtls_mpi_cmp_mpi(&t, &u)) { T(mul(&x, &x, &E.i)); T(mul(&t, &x, &x)); if (mbedtls_mpi_cmp_mpi(&t, &u)) { r = -1; goto out; } }
    if (!mbedtls_mpi_cmp_int(&x, 0) && sign) { r = -1; goto out; }
    if (mbedtls_mpi_get_bit(&x, 0) != sign) T(mbedtls_mpi_sub_mpi(&x, &E.p, &x));
    T(mbedtls_mpi_copy(&o->v[0], &x)); T(mbedtls_mpi_lset(&o->v[2], 1)); T(mul(&o->v[3], &x, &o->v[1]));
out: mbedtls_mpi_free(&u); mbedtls_mpi_free(&v); mbedtls_mpi_free(&e); mbedtls_mpi_free(&one); mbedtls_mpi_free(&t); mbedtls_mpi_free(&x); return r;
}
static int ed_ready(void)
{
    int r; mp t, e; uint8_t b[32]; if (E.ok) return 0; mbedtls_mpi_init(&t); mbedtls_mpi_init(&e);
    mbedtls_mpi_init(&E.p); mbedtls_mpi_init(&E.L); mbedtls_mpi_init(&E.d); mbedtls_mpi_init(&E.d2); mbedtls_mpi_init(&E.i); pt_init(&E.B);
    T(mbedtls_mpi_lset(&E.p, 1)); T(mbedtls_mpi_shift_l(&E.p, 255)); T(mbedtls_mpi_sub_int(&E.p, &E.p, 19));
    T(mbedtls_mpi_read_string(&E.L, 16, "1000000000000000000000000000000014DEF9DEA2F79CD65812631A5CF5D3ED"));
    T(mbedtls_mpi_lset(&t, 121666)); T(mbedtls_mpi_inv_mod(&e, &t, &E.p)); T(mbedtls_mpi_mul_int(&t, &e, 121665)); T(mbedtls_mpi_mod_mpi(&t, &t, &E.p)); T(mbedtls_mpi_sub_mpi(&E.d, &E.p, &t)); T(add(&E.d2, &E.d, &E.d));      /* d = -121665/121666 */
    T(mbedtls_mpi_sub_int(&e, &E.p, 1)); T(mbedtls_mpi_shift_r(&e, 2)); T(mbedtls_mpi_lset(&t, 2)); T(mbedtls_mpi_exp_mod(&E.i, &t, &e, &E.p, 0));                    /* the root of -1 */
    memset(b, 0x66, 32); b[0] = 0x58; T(pt_unpack(&E.B, b)); E.ok = 1;                              /* y = 4/5, x even */
out: mbedtls_mpi_free(&t); mbedtls_mpi_free(&e); return r;
}
static int mod_L(mp *o, const uint8_t h[64]) { int r = mbedtls_mpi_read_binary_le(o, h, 64); return r ? r : mbedtls_mpi_mod_mpi(o, o, &E.L); }
static int secret(const uint8_t seed[32], uint8_t h[64]) { struct part p = { seed, 32 }; if (sha(h, &p, 1)) return -1; h[0] &= 248; h[31] = (uint8_t)((h[31] & 127) | 64); return 0; }
int ap_ed25519_public(uint8_t pub[32], const uint8_t seed[32])
{
    uint8_t h[64]; mp a; pt P; int r; if (ed_ready() || secret(seed, h)) return -1; mbedtls_mpi_init(&a); pt_init(&P);
    T(mbedtls_mpi_read_binary_le(&a, h, 32)); T(pt_mul(&P, &a, &E.B)); T(pt_pack(pub, &P));
out: mbedtls_mpi_free(&a); pt_free(&P); return r ? -1 : 0;
}
int ap_ed25519_sign(uint8_t sig[64], const uint8_t seed[32], const uint8_t pub[32], const uint8_t *m, size_t n)
{
    uint8_t h[64], x[64]; struct part a1[2], a2[3]; mp a, q, k; pt P; int r; if (ed_ready() || secret(seed, h)) return -1;
    mbedtls_mpi_init(&a); mbedtls_mpi_init(&q); mbedtls_mpi_init(&k); pt_init(&P);
    a1[0].p = h + 32; a1[0].n = 32; a1[1].p = m; a1[1].n = n; T(sha(x, a1, 2)); T(mod_L(&q, x)); T(pt_mul(&P, &q, &E.B)); T(pt_pack(sig, &P));
    a2[0].p = sig; a2[0].n = 32; a2[1].p = pub; a2[1].n = 32; a2[2].p = m; a2[2].n = n; T(sha(x, a2, 3)); T(mod_L(&k, x));
    T(mbedtls_mpi_read_binary_le(&a, h, 32)); T(mbedtls_mpi_mul_mpi(&k, &k, &a)); T(mbedtls_mpi_add_mpi(&k, &k, &q)); T(mbedtls_mpi_mod_mpi(&k, &k, &E.L)); T(mbedtls_mpi_write_binary_le(&k, sig + 32, 32));
out: mbedtls_mpi_free(&a); mbedtls_mpi_free(&q); mbedtls_mpi_free(&k); pt_free(&P); return r ? -1 : 0;
}
int ap_ed25519_verify(const uint8_t sig[64], const uint8_t pub[32], const uint8_t *m, size_t n)
{
    uint8_t x[64], got[32]; struct part a[3]; mp s, k; pt A, P, Q; int r; if (ed_ready()) return -1; mbedtls_mpi_init(&s); mbedtls_mpi_init(&k); pt_init(&A); pt_init(&P); pt_init(&Q);
    a[0].p = sig; a[0].n = 32; a[1].p = pub; a[1].n = 32; a[2].p = m; a[2].n = n;
    T(mbedtls_mpi_read_binary_le(&s, sig + 32, 32)); if (mbedtls_mpi_cmp_mpi(&s, &E.L) >= 0) { r = -1; goto out; }
    T(pt_unpack(&A, pub)); T(sha(x, a, 3)); T(mod_L(&k, x));
    /* R = sB - kA: with -A = (-x, y) */
    if (mbedtls_mpi_cmp_int(&A.v[0], 0)) { T(mbedtls_mpi_sub_mpi(&A.v[0], &E.p, &A.v[0])); T(mbedtls_mpi_sub_mpi(&A.v[3], &E.p, &A.v[3])); }
    T(pt_mul(&P, &s, &E.B)); T(pt_mul(&Q, &k, &A)); T(pt_add(&P, &P, &Q)); T(pt_pack(got, &P)); r = memcmp(got, sig, 32) ? -1 : 0;
out: mbedtls_mpi_free(&s); mbedtls_mpi_free(&k); pt_free(&A); pt_free(&P); pt_free(&Q); return r ? -1 : 0;
}

/* ---- SRP-6a: RFC 5054's 3072-bit group (= RFC 3526, group 15), g = 5, SHA-512 ---- */
static const char N3072[] =
"FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A08798E3404DDEF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245"
"E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7EDEE386BFB5A899FA5AE9F24117C4B1FE649286651ECE45B3DC2007CB8A163BF0598DA48361C55D39A69163FA8FD24CF5F"
"83655D23DCA3AD961C62F356208552BB9ED529077096966D670C354E4ABC9804F1746C08CA18217C32905E462E36CE3BE39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9"
"DE2BCBF6955817183995497CEA956AE515D2261898FA051015728E5A8AAAC42DAD33170D04507A33A85521ABDF1CBA64ECFB850458DBEF0A8AEA71575D060C7DB3970F85A6E1E4C7"
"ABF5AE8CDB0933D71E8C94E04A25619DCEE3D2261AD2EE6BF12FFA06D98A0864D87602733EC86A64521F2B18177B200CBBE117577A615D6C770988C0BAD946E208E24FA074E5AB31"
"43DB5BFCE0FD108E4B82D120A93AD2CAFFFFFFFFFFFFFFFF";
static size_t skip0(const uint8_t *b, size_t n) { size_t i = 0; while (i + 1 < n && !b[i]) i++; return i; }
static int group(mp *N, mp *g, uint8_t n[384], uint8_t gp[384]) { int r = mbedtls_mpi_read_string(N, 16, N3072); if (!r) r = mbedtls_mpi_lset(g, 5); if (!r) r = mbedtls_mpi_write_binary(N, n, 384); memset(gp, 0, 384); gp[383] = 5; return r; }
int ap_srp_start(struct ap_srp *s, const char *user, const char *code, const uint8_t *salt, const uint8_t *b)
{
    mp N, g, x, k, v, t; uint8_t n[384], gp[384], h[64]; struct part a[3]; int r;
    mbedtls_mpi_init(&N); mbedtls_mpi_init(&g); mbedtls_mpi_init(&x); mbedtls_mpi_init(&k); mbedtls_mpi_init(&v); mbedtls_mpi_init(&t);
    if (salt) memcpy(s->salt, salt, 16); else T(ap_random(s->salt, 16));
    if (b) memcpy(s->b, b, 32); else T(ap_random(s->b, 32));
    T(group(&N, &g, n, gp));
    a[0].p = user; a[0].n = strlen(user); a[1].p = ":"; a[1].n = 1; a[2].p = code; a[2].n = strlen(code); T(sha(h, a, 3));
    a[0].p = s->salt; a[0].n = 16; a[1].p = h; a[1].n = 64; { uint8_t h2[64]; T(sha(h2, a, 2)); T(mbedtls_mpi_read_binary(&x, h2, 64)); }
    T(mbedtls_mpi_exp_mod(&v, &g, &x, &N, 0)); T(mbedtls_mpi_write_binary(&v, s->v, 384));
    a[0].p = n; a[0].n = 384; a[1].p = gp; a[1].n = 384; T(sha(h, a, 2)); T(mbedtls_mpi_read_binary(&k, h, 64));
    T(mbedtls_mpi_read_binary(&x, s->b, 32)); T(mbedtls_mpi_exp_mod(&t, &g, &x, &N, 0)); T(mbedtls_mpi_mul_mpi(&k, &k, &v)); T(mbedtls_mpi_add_mpi(&t, &t, &k)); T(mbedtls_mpi_mod_mpi(&t, &t, &N));
    T(mbedtls_mpi_write_binary(&t, s->B, 384));
out: mbedtls_mpi_free(&N); mbedtls_mpi_free(&g); mbedtls_mpi_free(&x); mbedtls_mpi_free(&k); mbedtls_mpi_free(&v); mbedtls_mpi_free(&t); return r ? -1 : 0;
}
int ap_srp_check(struct ap_srp *s, const char *user, const uint8_t *A, size_t al, const uint8_t *proof, size_t pl, uint8_t answer[64])
{
    mp N, g, a, u, v, t; uint8_t n[384], gp[384], A3[384], S[384], h[64], hn[64], hg[64], hu[64]; struct part p[6]; int r, i; size_t z; const uint8_t five = 5;
    if (al < 1 || al > 384 || pl != 64) return -1; memset(A3, 0, 384); memcpy(A3 + 384 - al, A, al);
    mbedtls_mpi_init(&N); mbedtls_mpi_init(&g); mbedtls_mpi_init(&a); mbedtls_mpi_init(&u); mbedtls_mpi_init(&v); mbedtls_mpi_init(&t);
    T(group(&N, &g, n, gp)); T(mbedtls_mpi_read_binary(&a, A3, 384)); T(mbedtls_mpi_mod_mpi(&t, &a, &N)); if (!mbedtls_mpi_cmp_int(&t, 0)) { r = -1; goto out; }
    p[0].p = A3; p[0].n = 384; p[1].p = s->B; p[1].n = 384; T(sha(h, p, 2)); T(mbedtls_mpi_read_binary(&u, h, 64));
    T(mbedtls_mpi_read_binary(&v, s->v, 384)); T(mbedtls_mpi_exp_mod(&t, &v, &u, &N, 0)); T(mbedtls_mpi_mul_mpi(&t, &t, &a)); T(mbedtls_mpi_mod_mpi(&t, &t, &N));
    T(mbedtls_mpi_read_binary(&v, s->b, 32)); T(mbedtls_mpi_exp_mod(&a, &t, &v, &N, 0)); T(mbedtls_mpi_write_binary(&a, S, 384));
    z = skip0(S, 384); p[0].p = S + z; p[0].n = 384 - z; T(sha(s->K, p, 1));
    p[0].p = n; p[0].n = 384; T(sha(hn, p, 1)); p[0].p = &five; p[0].n = 1; T(sha(hg, p, 1)); p[0].p = user; p[0].n = strlen(user); T(sha(hu, p, 1));
    for (i = 0; i < 64; i++) hn[i] ^= hg[i];
    p[0].p = hn; p[0].n = 64; p[1].p = hu; p[1].n = 64; p[2].p = s->salt; p[2].n = 16; z = skip0(A3, 384); p[3].p = A3 + z; p[3].n = 384 - z; z = skip0(s->B, 384); p[4].p = s->B + z; p[4].n = 384 - z; p[5].p = s->K; p[5].n = 64;
    T(sha(h, p, 6)); { uint8_t d = 0; for (i = 0; i < 64; i++) d |= (uint8_t)(h[i] ^ proof[i]); if (d) { r = -1; goto out; } }
    z = skip0(A3, 384); p[0].p = A3 + z; p[0].n = 384 - z; p[1].p = h; p[1].n = 64; p[2].p = s->K; p[2].n = 64; T(sha(answer, p, 3));
out: mbedtls_mpi_free(&N); mbedtls_mpi_free(&g); mbedtls_mpi_free(&a); mbedtls_mpi_free(&u); mbedtls_mpi_free(&v); mbedtls_mpi_free(&t); return r ? -1 : 0;
}

/* ---- TLV8: type, length, value; longer than 255 goes on in items of the same type ---- */
int ap_tlv_put(struct ap_tlv *t, int type, const void *v, size_t n)
{
    const uint8_t *p = v;
    do { size_t k = n > 255 ? 255 : n; if (t->n + k + 2 > sizeof t->b) return -1; t->b[t->n++] = (uint8_t)type; t->b[t->n++] = (uint8_t)k; memcpy(t->b + t->n, p, k); t->n += k; p += k; n -= k; } while (n);
    return 0;
}
int ap_tlv_get(const uint8_t *b, size_t n, int type, uint8_t *out, size_t cap)
{
    size_t i = 0, o = 0; int found = 0, more = 0;
    while (i + 2 <= n) {
        size_t k = b[i + 1]; if (i + 2 + k > n) return -1;
        if (b[i] == type && (!found || more)) { if (o + k > cap) return -1; memcpy(out + o, b + i + 2, k); o += k; found = 1; more = k == 255; }
        else if (found) break;
        i += 2 + k;
    }
    return found ? (int)o : -1;
}
