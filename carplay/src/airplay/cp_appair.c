#include "cp_appair.h"
#include "cp_mfi.h"
#include <stdio.h>
#include <string.h>
#include "mbedtls/aes.h"
#include "mbedtls/sha1.h"
#include "mbedtls/sha256.h"
#include "mbedtls/sha512.h"
enum { T_ID = 1, T_SALT, T_KEY, T_PROOF, T_ENC, T_STATE, T_ERROR, T_SIG = 10 };
#define USER "Pair-Setup"
#define CODE "3939"            /* CarPlay's fixed code, the same in every car */

static void hex(char *o, const uint8_t *b, int n) { int i; for (i = 0; i < n; i++) sprintf(o + 2 * i, "%02x", b[i]); }
static void save(struct ap_pair *p)
{
    FILE *f; if (!p->file || !(f = fopen(p->file, "wb"))) return;
    fwrite("CPP1", 1, 4, f); fwrite(p->seed, 1, 32, f); fwrite(p->id, 1, sizeof p->id, f); fwrite(p->phone, sizeof p->phone[0], AP_PHONES, f); fwrite(&p->nphone, sizeof p->nphone, 1, f); fclose(f);
}
int ap_pair_init(struct ap_pair *p, const char *file, struct cp_mfi *mfi)
{
    FILE *f; char m[4]; int ok = 0; uint8_t h[64];
    memset(p, 0, sizeof *p); p->file = file; p->mfi = mfi;
    if (file && (f = fopen(file, "rb"))) {
        ok = fread(m, 1, 4, f) == 4 && !memcmp(m, "CPP1", 4) && fread(p->seed, 1, 32, f) == 32 && fread(p->id, 1, sizeof p->id, f) == sizeof p->id
            && fread(p->phone, sizeof p->phone[0], AP_PHONES, f) == AP_PHONES && fread(&p->nphone, sizeof p->nphone, 1, f) == 1 && p->nphone >= 0 && p->nphone <= AP_PHONES && !p->id[sizeof p->id - 1];
        fclose(f);
    }
    if (!ok) {
        memset(p->phone, 0, sizeof p->phone); p->nphone = 0;
        if (ap_random(p->seed, 32) || ap_random(h, 16)) return -1;
        h[6] = (uint8_t)((h[6] & 15) | 0x40); h[8] = (uint8_t)((h[8] & 63) | 0x80);
        hex(p->id, h, 4); p->id[8] = '-'; hex(p->id + 9, h + 4, 2); p->id[13] = '-'; hex(p->id + 14, h + 6, 2); p->id[18] = '-'; hex(p->id + 19, h + 8, 2); p->id[23] = '-'; hex(p->id + 24, h + 10, 6);
    }
    if (ap_ed25519_public(p->pub, p->seed) || mbedtls_sha512(p->pub, 32, h, 0)) return -1;
    hex(p->pub_hex, p->pub, 32); sprintf(p->device, "%02X:%02X:%02X:%02X:%02X:%02X", (h[0] & 0xfc) | 2, h[1], h[2], h[3], h[4], h[5]);
    if (!ok) save(p);
    return 0;
}
void ap_pair_connection(struct ap_pair *p) { p->step = p->vstep = p->verified = p->proven = 0; memset(p->shared, 0, 32); memset(p->es, 0, 32); p->why = 0; }
static int refuse(struct ap_pair *p, struct ap_tlv *o, int state, const char *why) { uint8_t s = (uint8_t)state, e = 2; o->n = 0; ap_tlv_put(o, T_STATE, &s, 1); ap_tlv_put(o, T_ERROR, &e, 1); p->why = why; return 0; }
static struct ap_phone *known(struct ap_pair *p, const char *id) { int i; for (i = 0; i < p->nphone; i++) if (!strcmp(p->phone[i].id, id)) return &p->phone[i]; return 0; }
static void remember(struct ap_pair *p, const char *id, const uint8_t key[32])
{
    struct ap_phone *f = known(p, id);
    if (!f) { if (p->nphone == AP_PHONES) { memmove(p->phone, p->phone + 1, sizeof p->phone[0] * (AP_PHONES - 1)); p->nphone--; } f = &p->phone[p->nphone++]; }
    memset(f, 0, sizeof *f); strcpy(f->id, id); memcpy(f->key, key, 32); save(p);
}
int ap_pair_setup(struct ap_pair *p, const uint8_t *in, size_t n, struct ap_tlv *o)
{
    uint8_t s = 0, a[400], b[512], k[32], nc[12], x[32], sig[64], key[32], m[200]; int al, bl, il; char id[64]; struct ap_tlv t; size_t z;
    o->n = 0; if (ap_tlv_get(in, n, T_STATE, &s, 1) != 1) return refuse(p, o, 2, "no state");
    if (s == 1) {
        if (ap_srp_start(&p->srp, USER, CODE, 0, 0)) return refuse(p, o, 2, "key exchange");
        p->step = 1; s = 2; for (z = 0; z < 383 && !p->srp.B[z]; z++) ;
        ap_tlv_put(o, T_STATE, &s, 1); ap_tlv_put(o, T_KEY, p->srp.B + z, 384 - z); return ap_tlv_put(o, T_SALT, p->srp.salt, 16);
    }
    if (s == 3) {
        al = ap_tlv_get(in, n, T_KEY, a, sizeof a); bl = ap_tlv_get(in, n, T_PROOF, b, sizeof b);
        if (p->step != 1 || al < 1 || bl < 1 || ap_srp_check(&p->srp, USER, a, (size_t)al, b, (size_t)bl, sig)) { p->step = 0; return refuse(p, o, 4, "the phone's proof is wrong"); }
        p->step = 2; s = 4; ap_tlv_put(o, T_STATE, &s, 1); return ap_tlv_put(o, T_PROOF, sig, 64);
    }
    if (s != 5 || p->step != 2) return refuse(p, o, s == 5 ? 6 : 2, "out of order");
    p->step = 0; bl = ap_tlv_get(in, n, T_ENC, b, sizeof b); ap_nonce_text(nc, "PS-Msg05");
    if (bl < 17 || ap_hkdf(p->srp.K, 64, "Pair-Setup-Encrypt-Salt", "Pair-Setup-Encrypt-Info", k) || ap_open(k, nc, 0, 0, b, (size_t)bl, b)) return refuse(p, o, 6, "the phone's message does not open");
    bl -= 16; memset(id, 0, sizeof id); il = ap_tlv_get(b, (size_t)bl, T_ID, (uint8_t *)id, sizeof id - 1);
    if (il < 1 || ap_tlv_get(b, (size_t)bl, T_KEY, key, 32) != 32 || ap_tlv_get(b, (size_t)bl, T_SIG, sig, 64) != 64 || ap_hkdf(p->srp.K, 64, "Pair-Setup-Controller-Sign-Salt", "Pair-Setup-Controller-Sign-Info", x)) return refuse(p, o, 6, "the phone's message lacks something");
    memcpy(m, x, 32); memcpy(m + 32, id, (size_t)il); memcpy(m + 32 + il, key, 32);
    if (ap_ed25519_verify(sig, key, m, (size_t)il + 64)) return refuse(p, o, 6, "the phone's signature is wrong");
    if (ap_hkdf(p->srp.K, 64, "Pair-Setup-Accessory-Sign-Salt", "Pair-Setup-Accessory-Sign-Info", x)) return refuse(p, o, 6, "key");
    il = (int)strlen(p->id); memcpy(m, x, 32); memcpy(m + 32, p->id, (size_t)il); memcpy(m + 32 + il, p->pub, 32);
    if (ap_ed25519_sign(sig, p->seed, p->pub, m, (size_t)il + 64)) return refuse(p, o, 6, "signing");
    t.n = 0; ap_tlv_put(&t, T_ID, p->id, (size_t)il); ap_tlv_put(&t, T_KEY, p->pub, 32); ap_tlv_put(&t, T_SIG, sig, 64); ap_nonce_text(nc, "PS-Msg06");
    if (ap_seal(k, nc, 0, 0, t.b, t.n, b)) return refuse(p, o, 6, "sealing");
    remember(p, id, key); s = 6; ap_tlv_put(o, T_STATE, &s, 1); return ap_tlv_put(o, T_ENC, b, t.n + 16);
}
int ap_pair_verify(struct ap_pair *p, const uint8_t *in, size_t n, struct ap_tlv *o)
{
    uint8_t s = 0, b[512], k[32], nc[12], sig[64], m[200]; int bl, il; char id[64]; struct ap_tlv t; struct ap_phone *f;
    o->n = 0; if (ap_tlv_get(in, n, T_STATE, &s, 1) != 1) return refuse(p, o, 2, "no state");
    if (s == 1) {
        p->verified = 0; p->vstep = 0;
        if (ap_tlv_get(in, n, T_KEY, p->peer, 32) != 32 || ap_random(p->es, 32) || ap_x25519(p->ep, p->es, 0) || ap_x25519(p->shared, p->es, p->peer)) return refuse(p, o, 2, "key exchange");
        il = (int)strlen(p->id); memcpy(m, p->ep, 32); memcpy(m + 32, p->id, (size_t)il); memcpy(m + 32 + il, p->peer, 32);
        if (ap_ed25519_sign(sig, p->seed, p->pub, m, (size_t)il + 64) || ap_hkdf(p->shared, 32, "Pair-Verify-Encrypt-Salt", "Pair-Verify-Encrypt-Info", k)) return refuse(p, o, 2, "signing");
        t.n = 0; ap_tlv_put(&t, T_ID, p->id, (size_t)il); ap_tlv_put(&t, T_SIG, sig, 64); ap_nonce_text(nc, "PV-Msg02"); if (ap_seal(k, nc, 0, 0, t.b, t.n, b)) return refuse(p, o, 2, "sealing");
        p->vstep = 1; s = 2; ap_tlv_put(o, T_STATE, &s, 1); ap_tlv_put(o, T_KEY, p->ep, 32); return ap_tlv_put(o, T_ENC, b, t.n + 16);
    }
    if (s != 3 || p->vstep != 1) return refuse(p, o, 4, "out of order");
    p->vstep = 0; bl = ap_tlv_get(in, n, T_ENC, b, sizeof b); ap_nonce_text(nc, "PV-Msg03");
    if (bl < 17 || ap_hkdf(p->shared, 32, "Pair-Verify-Encrypt-Salt", "Pair-Verify-Encrypt-Info", k) || ap_open(k, nc, 0, 0, b, (size_t)bl, b)) return refuse(p, o, 4, "the phone's message does not open");
    bl -= 16; memset(id, 0, sizeof id); il = ap_tlv_get(b, (size_t)bl, T_ID, (uint8_t *)id, sizeof id - 1);
    if (il < 1 || ap_tlv_get(b, (size_t)bl, T_SIG, sig, 64) != 64) return refuse(p, o, 4, "the phone's message lacks something");
    if (!(f = known(p, id))) return refuse(p, o, 4, "a phone we do not know: it pairs again");
    memcpy(m, p->peer, 32); memcpy(m + 32, id, (size_t)il); memcpy(m + 32 + il, p->ep, 32);
    if (ap_ed25519_verify(sig, f->key, m, (size_t)il + 64)) return refuse(p, o, 4, "the phone's signature is wrong");
    p->verified = 1; s = 4; return ap_tlv_put(o, T_STATE, &s, 1);
}
/* one byte 1 and the phone's X25519 key -> our key, certificate, signature over both keys (encrypted with their shared secret) */
int ap_auth_setup(struct ap_pair *p, const uint8_t *in, size_t n, uint8_t *o, size_t cap)
{
    uint8_t es[32], ep[32], sh[32], d[32], sig[64], b[64], h[20], h2[20], block[16]; size_t c, off = 0, w; mbedtls_aes_context a; int r;
    if (!p->mfi) { p->why = "no Apple identity"; return -1; }
    c = p->mfi->certificate_len; if (n != 33 || in[0] != 1 || cap < 32 + 4 + c + 4 + 64) { p->why = "odd auth-setup"; return -1; }
    if (ap_random(es, 32) || ap_x25519(ep, es, 0) || ap_x25519(sh, es, in + 1)) { p->why = "key exchange"; return -1; }
    memcpy(b, ep, 32); memcpy(b + 32, in + 1, 32); if (mbedtls_sha256(b, 64, d, 0) || p->mfi->sign(p->mfi, d, sig)) { p->why = "signing with the Apple identity"; return -1; }
    memcpy(b, "AES-KEY", 7); memcpy(b + 7, sh, 32); if (mbedtls_sha1(b, 39, h)) return -1;
    memcpy(b, "AES-IV", 6); memcpy(b + 6, sh, 32); if (mbedtls_sha1(b, 38, h2)) return -1;
    mbedtls_aes_init(&a); r = mbedtls_aes_setkey_enc(&a, h, 128);         /* counter mode, 64 bytes */
    for (off = 0; !r && off < 64; off += 16) { int i; r = mbedtls_aes_crypt_ecb(&a, MBEDTLS_AES_ENCRYPT, h2, block); for (i = 0; i < 16; i++) sig[off + i] ^= block[i]; for (i = 15; i >= 0 && !++h2[i]; i--) ; }
    mbedtls_aes_free(&a); if (r) return -1;
    memcpy(o, ep, 32); w = 32; o[w++] = (uint8_t)(c >> 24); o[w++] = (uint8_t)(c >> 16); o[w++] = (uint8_t)(c >> 8); o[w++] = (uint8_t)c; memcpy(o + w, p->mfi->certificate, c); w += c;
    o[w++] = 0; o[w++] = 0; o[w++] = 0; o[w++] = 64; memcpy(o + w, sig, 64); p->proven = 1; return (int)w + 64;
}
