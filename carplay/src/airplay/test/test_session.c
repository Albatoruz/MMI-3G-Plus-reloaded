/* A whole AirPlay session with a stand-in iPhone, over lwIP's TCP and UDP (loopback), PC only:
 *   unknown phone -> pair-setup (also with a wrong code) -> pair-verify -> encrypted control channel -> auth-setup, checked against the
 *   certificate -> /info -> SETUP -> clock, event channel, sound -> the picture stream, encrypted -> teardown -> a second visit, which needs no pairing.
 * The phone's half (SRP, keys, sealing) is written here again from the protocol, on mbed TLS, sharing only the primitives that
 * test_apcrypto holds against other implementations.   test_session CERTS FILM.h264 */
#include <winsock2.h>
#include <windows.h>
#undef ERROR
#include "cp_apserver.h"
#include "cp_apmedia.h"
#include "cp_appair.h"
#include "cp_bplist.h"
#include "cp_plist.h"
#include "cp_mfi.h"
#include "cp_entropy.h"
#include "../../video/cp_video.h"
#include "vectors.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mbedtls/bignum.h"
#include "mbedtls/sha512.h"
#include "mbedtls/sha256.h"
#include "mbedtls/sha1.h"
#include "mbedtls/aes.h"
#include "mbedtls/ecdsa.h"
#include "lwip/init.h"
#include "lwip/sys.h"
#include "lwip/netif.h"
#include "lwip/timeouts.h"
static int bad, checks; static void ok(const char *w, int y) { checks++; if (!y) bad++; printf("  %-66s %s\n", w, y ? "ok" : "FAIL"); }
static void *carf, *phonef; static int phone_done;
static void pump(void *c) { (void)c; sys_check_timeouts(); netif_poll_all(); if (!phone_done) SwitchToFiber(phonef); netif_poll_all(); }
static void yield(void) { SwitchToFiber(carf); }

/* ---- a connection of the phone's ---- */
struct con { struct tcp_pcb *p; uint8_t b[70000]; size_t n; int up, closed; };
static err_t c_recv(void *a, struct tcp_pcb *p, struct pbuf *b, err_t e) { struct con *c = a; (void)e; if (!b) { c->closed = 1; return ERR_OK; } if (c->n + b->tot_len > sizeof c->b) return ERR_MEM; pbuf_copy_partial(b, c->b + c->n, b->tot_len, 0); c->n += b->tot_len; tcp_recved(p, b->tot_len); pbuf_free(b); return ERR_OK; }
static void c_err(void *a, err_t e) { struct con *c = a; (void)e; c->p = 0; c->closed = 1; }
static err_t c_up(void *a, struct tcp_pcb *p, err_t e) { struct con *c = a; (void)p; c->up = e == ERR_OK; return ERR_OK; }
static const ip_addr_t me = IPADDR6_INIT_HOST(0, 0, 0, 1);
static int dial(struct con *c, int port)
{ u32_t t = sys_now(); memset(c, 0, sizeof *c); c->p = tcp_new_ip_type(IPADDR_TYPE_V6); tcp_bind(c->p, &me, 0); tcp_arg(c->p, c); tcp_recv(c->p, c_recv); tcp_err(c->p, c_err); if (tcp_connect(c->p, &me, (u16_t)port, c_up) != ERR_OK) return -1; while (!c->up && !c->closed && sys_now() - t < 3000) yield(); return c->up ? 0 : -1; }
static int put(struct con *c, const uint8_t *b, size_t n)
{ u32_t t = sys_now(); while (n) { size_t k = c->p ? tcp_sndbuf(c->p) : 0; if (!c->p || sys_now() - t > 5000) return -1; if (k > n) k = n; if (k > 5000) k = 5000; if (k && tcp_write(c->p, b, (u16_t)k, TCP_WRITE_FLAG_COPY) == ERR_OK) { b += k; n -= k; tcp_output(c->p); } yield(); } return 0; }
static void hang_up(struct con *c) { if (c->p) { tcp_arg(c->p, 0); tcp_recv(c->p, 0); tcp_err(c->p, 0); tcp_close(c->p); c->p = 0; } }
/* ---- requests; encrypted once ck is there ---- */
static int enc; static uint8_t kout[32], kin[32]; static uint64_t nout, nin; static uint8_t in[70000]; static size_t inn; static int cseq;
static int seal_out(struct con *c, const uint8_t *b, size_t n, size_t piece)
{ static uint8_t o[17000]; uint8_t nc[12]; while (n) { size_t k = n > piece ? piece : n; o[0] = (uint8_t)k; o[1] = (uint8_t)(k >> 8); ap_nonce_count(nc, nout++); ap_seal(kout, nc, o, 2, b, k, o + 2); if (put(c, o, k + 18)) return -1; b += k; n -= k; } return 0; }
static int ask(struct con *c, const char *method, const char *uri, const uint8_t *body, size_t n, const uint8_t **ans, size_t *an)
{
    static uint8_t r[40000]; static uint8_t reply[70000]; int h = snprintf((char *)r, 300, "%s %s RTSP/1.0\r\nCSeq: %d\r\nContent-Length: %u\r\n\r\n", method, uri, ++cseq, (unsigned)n); u32_t t = sys_now(); size_t he, cl; char *p;
    memcpy(r + h, body, n); inn = 0; if (enc ? seal_out(c, r, h + n, 700) : put(c, r, h + n)) return -1;
    for (;;) {
        if (enc) { while (c->n >= 2 && c->n >= (size_t)(c->b[0] | c->b[1] << 8) + 18) { size_t k = c->b[0] | c->b[1] << 8; uint8_t nc[12]; ap_nonce_count(nc, nin++); if (ap_open(kin, nc, c->b, 2, c->b + 2, k + 16, in + inn)) return -2; inn += k; memmove(c->b, c->b + k + 18, c->n - k - 18); c->n -= k + 18; } }
        else { memcpy(in + inn, c->b, c->n); inn += c->n; c->n = 0; }
        in[inn] = 0; p = strstr((char *)in, "\r\n\r\n");
        if (p) { he = (uint8_t *)p + 4 - in; p = strstr((char *)in, "Content-Length:"); cl = p && (uint8_t *)p < in + he ? strtoul(p + 15, 0, 10) : 0; if (inn >= he + cl) { memcpy(reply, in + he, cl); if (ans) *ans = reply; if (an) *an = cl; return atoi((char *)in + 9); } }
        if (c->closed || sys_now() - t > 5000) return -3; yield();
    }
}
static int ask_pl(struct con *c, const char *m, const char *uri, struct pl *d, struct pl **out)
{ size_t n = 0, an = 0; unsigned char *b = d ? bp_write(d, &n) : 0; const uint8_t *a = 0; int r = ask(c, m, uri, b ? b : (uint8_t *)"", n, &a, &an); free(b); pl_free(d); if (out) *out = an ? bp_read(a, an) : 0; return r; }

/* ---- the phone's pairing ---- */
static uint8_t phone_seed[32], phone_pub[32], car_key[32], shared[32]; static char car_id[64]; static const char *phone_id = "11223344-5566-7788-99AA-BBCCDDEEFF00";
static void H(uint8_t o[64], const void *a, size_t an, const void *b, size_t bn, const void *c, size_t cn) { mbedtls_sha512_context x; mbedtls_sha512_init(&x); mbedtls_sha512_starts(&x, 0); mbedtls_sha512_update(&x, a, an); if (b) mbedtls_sha512_update(&x, b, bn); if (c) mbedtls_sha512_update(&x, c, cn); mbedtls_sha512_finish(&x, o); mbedtls_sha512_free(&x); }
static size_t z0(const uint8_t *b) { size_t i = 0; while (!b[i]) i++; return i; }
static int setup(struct con *c, const char *code)
{
    struct ap_tlv t; const uint8_t *a; size_t n; uint8_t s = 1, B[384], salt[16], A[384], g[384] = {0}, h[64], K[64], M[64], S[384], m[1200], k[32], x32[32], nc[12], sig[64], e[600]; int bl, l; mbedtls_mpi N, G, x, r, u, kk, v, w; size_t q;
    t.n = 0; ap_tlv_put(&t, 0, "\0", 1); ap_tlv_put(&t, 6, &s, 1); if (ask(c, "POST", "/pair-setup", t.b, t.n, &a, &n) != 200) return -1;
    if ((bl = ap_tlv_get(a, n, 3, m, 384)) < 300 || ap_tlv_get(a, n, 2, salt, 16) != 16) return -2; memset(B, 0, 384); memcpy(B + 384 - bl, m, bl);
    mbedtls_mpi_init(&N); mbedtls_mpi_init(&G); mbedtls_mpi_init(&x); mbedtls_mpi_init(&r); mbedtls_mpi_init(&u); mbedtls_mpi_init(&kk); mbedtls_mpi_init(&v); mbedtls_mpi_init(&w);
    g[383] = 5; mbedtls_mpi_read_binary(&N, s_N, 384); mbedtls_mpi_lset(&G, 5); ap_random(h, 32); mbedtls_mpi_read_binary(&r, h, 32);
    mbedtls_mpi_exp_mod(&w, &G, &r, &N, 0); mbedtls_mpi_write_binary(&w, A, 384);
    H(h, "Pair-Setup:", 11, code, 4, 0, 0); H(h, salt, 16, h, 64, 0, 0); mbedtls_mpi_read_binary(&x, h, 64); H(h, s_N, 384, g, 384, 0, 0); mbedtls_mpi_read_binary(&kk, h, 64); H(h, A, 384, B, 384, 0, 0); mbedtls_mpi_read_binary(&u, h, 64);
    mbedtls_mpi_exp_mod(&v, &G, &x, &N, 0); mbedtls_mpi_mul_mpi(&v, &v, &kk); mbedtls_mpi_read_binary(&w, B, 384); mbedtls_mpi_sub_mpi(&w, &w, &v); mbedtls_mpi_mod_mpi(&w, &w, &N); mbedtls_mpi_mul_mpi(&x, &x, &u); mbedtls_mpi_add_mpi(&x, &x, &r); mbedtls_mpi_exp_mod(&w, &w, &x, &N, 0); mbedtls_mpi_write_binary(&w, S, 384);
    q = z0(S); H(K, S + q, 384 - q, 0, 0, 0, 0); { uint8_t a1[64], b1[64]; int i; H(a1, s_N, 384, 0, 0, 0, 0); H(b1, "\5", 1, 0, 0, 0, 0); for (i = 0; i < 64; i++) m[i] = a1[i] ^ b1[i]; } H(m + 64, "Pair-Setup", 10, 0, 0, 0, 0); memcpy(m + 128, salt, 16); l = 144; q = z0(A); memcpy(m + l, A + q, 384 - q); l += 384 - (int)q; q = z0(B); memcpy(m + l, B + q, 384 - q); l += 384 - (int)q; H(M, m, l, K, 64, 0, 0);
    mbedtls_mpi_free(&N); mbedtls_mpi_free(&G); mbedtls_mpi_free(&x); mbedtls_mpi_free(&r); mbedtls_mpi_free(&u); mbedtls_mpi_free(&kk); mbedtls_mpi_free(&v); mbedtls_mpi_free(&w);
    q = z0(A); s = 3; t.n = 0; ap_tlv_put(&t, 6, &s, 1); ap_tlv_put(&t, 3, A + q, 384 - q); ap_tlv_put(&t, 4, M, 64); if (ask(c, "POST", "/pair-setup", t.b, t.n, &a, &n) != 200) return -3;
    if (ap_tlv_get(a, n, 7, &s, 1) == 1) return s; H(h, A + q, 384 - q, M, 64, K, 64); if (ap_tlv_get(a, n, 4, m, 64) != 64 || memcmp(m, h, 64)) return -4;
    ap_hkdf(K, 64, "Pair-Setup-Controller-Sign-Salt", "Pair-Setup-Controller-Sign-Info", x32); memcpy(m, x32, 32); memcpy(m + 32, phone_id, 36); memcpy(m + 68, phone_pub, 32); ap_ed25519_sign(sig, phone_seed, phone_pub, m, 100);
    t.n = 0; ap_tlv_put(&t, 1, phone_id, 36); ap_tlv_put(&t, 3, phone_pub, 32); ap_tlv_put(&t, 10, sig, 64); ap_hkdf(K, 64, "Pair-Setup-Encrypt-Salt", "Pair-Setup-Encrypt-Info", k); ap_nonce_text(nc, "PS-Msg05"); ap_seal(k, nc, 0, 0, t.b, t.n, e); l = (int)t.n + 16;
    s = 5; t.n = 0; ap_tlv_put(&t, 6, &s, 1); ap_tlv_put(&t, 5, e, l); if (ask(c, "POST", "/pair-setup", t.b, t.n, &a, &n) != 200 || (l = ap_tlv_get(a, n, 5, e, sizeof e)) < 17) return -5;
    ap_nonce_text(nc, "PS-Msg06"); if (ap_open(k, nc, 0, 0, e, l, e)) return -6; l -= 16; memset(car_id, 0, sizeof car_id); bl = ap_tlv_get(e, l, 1, (uint8_t *)car_id, 63); if (bl < 1 || ap_tlv_get(e, l, 3, car_key, 32) != 32 || ap_tlv_get(e, l, 10, sig, 64) != 64) return -7;
    ap_hkdf(K, 64, "Pair-Setup-Accessory-Sign-Salt", "Pair-Setup-Accessory-Sign-Info", m); memcpy(m + 32, car_id, bl); memcpy(m + 32 + bl, car_key, 32); return ap_ed25519_verify(sig, car_key, m, bl + 64) ? -8 : 0;
}
static int verify(struct con *c)
{
    struct ap_tlv t; const uint8_t *a; size_t n; uint8_t s = 1, es[32], ep[32], cp[32], e[600], k[32], nc[12], m[200], sig[64]; char id[64] = ""; int l, i;
    ap_random(es, 32); ap_x25519(ep, es, 0); t.n = 0; ap_tlv_put(&t, 6, &s, 1); ap_tlv_put(&t, 3, ep, 32); if (ask(c, "POST", "/pair-verify", t.b, t.n, &a, &n) != 200 || ap_tlv_get(a, n, 3, cp, 32) != 32 || (l = ap_tlv_get(a, n, 5, e, sizeof e)) < 17) return -1;
    ap_x25519(shared, es, cp); ap_hkdf(shared, 32, "Pair-Verify-Encrypt-Salt", "Pair-Verify-Encrypt-Info", k); ap_nonce_text(nc, "PV-Msg02"); if (ap_open(k, nc, 0, 0, e, l, e)) return -2;
    l -= 16; i = ap_tlv_get(e, l, 1, (uint8_t *)id, 63); if (i < 1 || ap_tlv_get(e, l, 10, sig, 64) != 64) return -3; memcpy(m, cp, 32); memcpy(m + 32, id, i); memcpy(m + 32 + i, ep, 32);
    if (*car_id && (strcmp(id, car_id) || ap_ed25519_verify(sig, car_key, m, i + 64))) return -4;
    memcpy(m, ep, 32); memcpy(m + 32, phone_id, 36); memcpy(m + 68, cp, 32); ap_ed25519_sign(sig, phone_seed, phone_pub, m, 100); t.n = 0; ap_tlv_put(&t, 1, phone_id, 36); ap_tlv_put(&t, 10, sig, 64); ap_nonce_text(nc, "PV-Msg03"); ap_seal(k, nc, 0, 0, t.b, t.n, e); l = (int)t.n + 16;
    s = 3; t.n = 0; ap_tlv_put(&t, 6, &s, 1); ap_tlv_put(&t, 5, e, l); if (ask(c, "POST", "/pair-verify", t.b, t.n, &a, &n) != 200) return -5; if (ap_tlv_get(a, n, 7, &s, 1) == 1) return s;
    ap_hkdf(shared, 32, "Control-Salt", "Control-Write-Encryption-Key", kout); ap_hkdf(shared, 32, "Control-Salt", "Control-Read-Encryption-Key", kin); nout = nin = 0; enc = 1; return 0;
}
static struct cp_mfi *mfi;
static int auth(struct con *c)      /* the car's signature, with the key inside its certificate */
{
    static const uint8_t oid[] = { 0x2a,0x86,0x48,0xce,0x3d,0x03,0x01,0x07,0x03,0x42,0x00,0x04 }; uint8_t q[33], es[32], sh[32], d[32], key[20], iv[20], b[64], sig[64], sb[16]; const uint8_t *a, *p; size_t n, cl, no = 0, i; mbedtls_aes_context x; mbedtls_ecp_group g; mbedtls_ecp_point Q; mbedtls_mpi r, s; int v;
    q[0] = 1; ap_random(es, 32); ap_x25519(q + 1, es, 0); if (ask(c, "POST", "/auth-setup", q, 33, &a, &n) != 200 || n < 104) return -1; cl = (size_t)a[32] << 24 | a[33] << 16 | a[34] << 8 | a[35]; if (n != 32 + 4 + cl + 4 + 64 || a[36 + cl + 3] != 64 || cl != mfi->certificate_len || memcmp(a + 36, mfi->certificate, cl)) return -2;
    ap_x25519(sh, es, a); memcpy(b, "AES-KEY", 7); memcpy(b + 7, sh, 32); mbedtls_sha1(b, 39, key); memcpy(b, "AES-IV", 6); memcpy(b + 6, sh, 32); mbedtls_sha1(b, 38, iv); mbedtls_aes_init(&x); mbedtls_aes_setkey_enc(&x, key, 128); for (no = 0; no < 64; no++) { if (!(no & 15)) { int j; mbedtls_aes_crypt_ecb(&x, MBEDTLS_AES_ENCRYPT, iv, sb); for (j = 15; j >= 0 && !++iv[j]; j--) ; } sig[no] = a[40 + cl + no] ^ sb[no & 15]; } mbedtls_aes_free(&x);
    memcpy(b, a, 32); memcpy(b + 32, q + 1, 32); mbedtls_sha256(b, 64, d, 0); for (p = 0, i = 0; i + sizeof oid + 64 < cl; i++) if (!memcmp(a + 36 + i, oid, sizeof oid)) p = a + 36 + i + sizeof oid - 1; if (!p) return -3;
    mbedtls_ecp_group_init(&g); mbedtls_ecp_point_init(&Q); mbedtls_mpi_init(&r); mbedtls_mpi_init(&s); mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_SECP256R1); v = mbedtls_ecp_point_read_binary(&g, &Q, p, 65); mbedtls_mpi_read_binary(&r, sig, 32); mbedtls_mpi_read_binary(&s, sig + 32, 32); if (!v) v = mbedtls_ecdsa_verify(&g, d, 32, &Q, &r, &s);
    mbedtls_ecp_group_free(&g); mbedtls_ecp_point_free(&Q); mbedtls_mpi_free(&r); mbedtls_mpi_free(&s); return v ? -4 : 0;
}

/* ---- the film as a phone sends it ---- */
static uint8_t *film; static long filmn; static uint8_t *want; static long wantn, gotn; static int same = 1, configs, frames;
static struct cp_video *vid; static long long vt; static struct ap_media media; static int key_asked, keys_seen;
static void video(void *c, const uint8_t *b, int n, int conf)
{ (void)c; if (gotn + n > wantn || memcmp(want + gotn, b, n)) same = 0; gotn += n; if (conf) configs++; else frames++; if (cp_video_push_au(vid, b, n)) same = 0; if (cp_video_ready(vid) && !vt) cp_video_play(vid, vt = 1000000); if (vt) cp_video_tick(vid, vt += 40000); }
static int sc_send(struct con *c, const uint8_t key[32], uint64_t *n, int kind, const uint8_t *b, size_t k, size_t step)
{
    static uint8_t o[400000]; uint8_t nc[12]; size_t t = kind ? k : k + 16, i; memset(o, 0, 128); o[0] = (uint8_t)t; o[1] = (uint8_t)(t >> 8); o[2] = (uint8_t)(t >> 16); o[4] = (uint8_t)kind; o[8] = 9;
    if (kind == 0) { ap_nonce_count(nc, (*n)++); ap_seal(key, nc, o, 128, b, k, o + 128); } else memcpy(o + 128, b, k);
    for (i = 0; i < 128 + t; i += step) if (put(c, o + i, 128 + t - i < step ? 128 + t - i : step)) return -1; return 0;
}
static int unit(long *at, long *end)     /* the next NAL unit */
{ long i = *end; while (i + 3 < filmn && (film[i] || film[i + 1] || film[i + 2] != 1)) i++; if (i + 3 >= filmn) return 0; *at = i + 3; for (i += 3; i + 3 <= filmn && (film[i] || film[i + 1] || film[i + 2] > 1); i++) ; *end = i + 3 > filmn ? filmn : i; return 1; }
static int play(struct con *c, const uint8_t key[32], int pics)
{
    static uint8_t au[300000], rec[600]; long a, e = 0; size_t n = 0; uint64_t cnt = 0; int r = 6, sps = 0, k = 0; uint8_t *p;
    want = malloc(filmn * 2); memcpy(rec + 90, "avcC", 4); p = rec + 94;
    while (k < pics && unit(&a, &e)) {
        int t = film[a] & 31, l = (int)(e - a);
        if (t == 7 && !sps) { p[0] = 1; p[1] = film[a + 1]; p[2] = film[a + 2]; p[3] = film[a + 3]; p[4] = 0xff; p[5] = 0xe1; p[6] = (uint8_t)(l >> 8); p[7] = (uint8_t)l; memcpy(p + 8, film + a, l); r = 8 + l; sps = 1; memcpy(want + wantn, "\0\0\0\1", 4); memcpy(want + wantn + 4, film + a, l); wantn += 4 + l; continue; }
        if (t == 8 && sps == 1) { p[r++] = 1; p[r++] = (uint8_t)(l >> 8); p[r++] = (uint8_t)l; memcpy(p + r, film + a, l); r += l; sps = 2; memcpy(want + wantn, "\0\0\0\1", 4); memcpy(want + wantn + 4, film + a, l); wantn += 4 + l; if (sc_send(c, key, &cnt, 1, rec, 0, 128) || sc_send(c, key, &cnt, 1, rec, 94 + r, 50) || sc_send(c, key, &cnt, 5, rec, 40, 999)) return -1; continue; }
        if (t != 1 && t != 5) continue;
        au[0] = 0; au[1] = (uint8_t)(l >> 16); au[2] = (uint8_t)(l >> 8); au[3] = (uint8_t)l; memcpy(au + 4, film + a, l); n = 4 + l; memcpy(want + wantn, "\0\0\0\1", 4); memcpy(want + wantn + 4, film + a, l); wantn += 4 + l;
        if (sc_send(c, key, &cnt, 0, au, n, k % 3 ? 1000 : 60000)) return -1; k++;
    }
    { u32_t t0 = sys_now(); while (frames < k && !c->closed && sys_now() - t0 < 3000) yield(); } return k;
}
static int clock_ok, clock_asked; static void clk(void *x, struct udp_pcb *u, struct pbuf *b, const ip_addr_t *f, u16_t p) { uint8_t q[32]; (void)x; (void)u; (void)f; (void)p; if (pbuf_copy_partial(b, q, 32, 0) == 32) { if (q[1] == 211 && q[8] == 0xAB && q[16]) clock_ok = 1; if (q[1] == 210) clock_asked = 1; } pbuf_free(b); }
static void udp_to(struct udp_pcb *u, int port, const uint8_t *b, int n) { struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, (u16_t)n, PBUF_RAM); pbuf_take(p, b, (u16_t)n); udp_sendto(u, p, &me, (u16_t)port); pbuf_free(p); yield(); yield(); }
static void WINAPI phone(void *x)
{
    static struct con c, ev, sc; struct pl *d, *l, *s, *r = 0; const struct pl *q; long long v = 0, evp = 0, tip = 0, scp = 0, sdp = 0; struct udp_pcb *u; uint8_t b[64] = { 0x80, 210, 0, 7 }, key[32]; int k; u32_t t; (void)x;
    ap_random(phone_seed, 32); ap_ed25519_public(phone_pub, phone_seed);
    ok("the phone connects", !dial(&c, 7000)); ok("a request before pairing is refused", ask(&c, "SETUP", "/1", (uint8_t *)"", 0, 0, 0) == 403);
    ok("an unknown phone is sent to pair first", verify(&c) == 2); ok("pairing with a wrong code is refused", setup(&c, "3938") == 2); ok("pairing works, both signatures are right", (k = setup(&c, "3939")) == 0); if (k) printf("    (%d)\n", k);
    ok("pair-verify works", (k = verify(&c)) == 0); if (k) printf("    (%d)\n", k);
    ok("auth-setup: the Apple certificate's key made the signature", (k = auth(&c)) == 0); if (k) printf("    (%d)\n", k);
    ok("/info over the encrypted channel", ask_pl(&c, "GET", "/info", 0, &r) == 200 && r); q = r ? pl_get(r, "displays") : 0; q = q ? pl_child_at(q, 0) : 0; ok("  one display 800 x 480, at most 25 pictures a second, knob", q && !pl_get_int(q, "widthPixels", &v) && v == 800 && !pl_get_int(q, "heightPixels", &v) && v == 480 && !pl_get_int(q, "maxFPS", &v) && v == 25 && !pl_get_int(q, "features", &v) && v == 2 && !pl_get_int(r, "features", &v) && v == 0x615653AEE2LL); pl_free(r); r = 0;
    u = udp_new_ip_type(IPADDR_TYPE_V6); udp_bind(u, &me, 0); udp_recv(u, clk, 0);
    d = pl_dict(); pl_set(d, "timingPort", pl_int(u->local_port)); pl_set(d, "keepAliveLowPower", pl_bool(1)); ok("SETUP of the session", ask_pl(&c, "SETUP", "/1", d, &r) == 200 && r && !pl_get_int(r, "eventPort", &evp) && !pl_get_int(r, "timingPort", &tip) && !pl_get_int(r, "keepAlivePort", &v) && evp && tip && v); pl_free(r); r = 0;
    ok("the event channel connects", !dial(&ev, (int)evp)); b[24] = 0xAB; udp_to(u, (int)tip, b, 32); ok("the car answers the clock question", clock_ok);
    s = pl_dict(); pl_set(s, "type", pl_int(110)); pl_set(s, "streamConnectionID", pl_int(-6148914691236517206LL)); l = pl_array(); pl_append(l, s); s = pl_dict(); pl_set(s, "type", pl_int(100)); pl_set(s, "streamConnectionID", pl_int(5)); pl_set(s, "audioType", pl_string("media")); pl_set(s, "audioFormat", pl_int(0x8000)); pl_append(l, s); d = pl_dict(); pl_set(d, "streams", l);
    ok("SETUP of picture and sound", ask_pl(&c, "SETUP", "/1", d, &r) == 200 && r && (q = pl_get(r, "streams")) && pl_count(q) == 2 && !pl_get_int(pl_child_at(q, 0), "dataPort", &scp) && !pl_get_int(pl_child_at(q, 1), "dataPort", &sdp) && !pl_get_int(pl_child_at(q, 1), "controlPort", &v) && scp && sdp && v); pl_free(r); r = 0;
    ok("RECORD", ask_pl(&c, "RECORD", "/1", 0, 0) == 200); udp_to(u, (int)sdp, b, 60); ok("sound is taken", media.sound_packets == 1);
    ap_hkdf(shared, 32, "DataStream-Salt12297829382473034410", "DataStream-Output-Encryption-Key", key);
    ok("the picture channel connects", !dial(&sc, (int)scp)); k = play(&sc, key, 60); ok("60 pictures arrive byte for byte, with their parameter sets", k == 60 && frames == 60 && configs == 1 && same && gotn == wantn); printf("    (%d sent, %d there, %ld bytes)\n", k, frames, gotn);
    t = sys_now(); key_asked = 1; while (!ev.n && sys_now() - t < 2000) yield();
    { uint8_t kk[32], nc[12], o[1200]; size_t n = ev.b[0] | ev.b[1] << 8; char *h; struct pl *cm; ap_hkdf(shared, 32, "Events-Salt", "Events-Write-Encryption-Key", kk); ap_nonce_count(nc, 0); k = ev.n == n + 18 && !ap_open(kk, nc, ev.b, 2, ev.b + 2, n + 16, o); o[k ? n : 0] = 0; h = k ? strstr((char *)o, "\r\n\r\n") : 0; cm = h ? bp_read((uint8_t *)h + 4, o + n - (uint8_t *)h - 4) : 0; ok("the car asks for a key picture on the event channel", cm && pl_get_string(cm, "type") && !strcmp(pl_get_string(cm, "type"), "forceKeyFrame")); pl_free(cm); }
    ok("/feedback", ask_pl(&c, "POST", "/feedback", 0, 0) == 200); d = pl_dict(); pl_set(d, "type", pl_string("modesChanged")); ok("/command", ask_pl(&c, "POST", "/command", d, 0) == 200);
    s = pl_dict(); pl_set(s, "type", pl_int(110)); l = pl_array(); pl_append(l, s); d = pl_dict(); pl_set(d, "streams", l); ok("the phone closes only the picture", ask_pl(&c, "TEARDOWN", "/1", d, 0) == 200 && !media.sc && !media.sc_l && media.snd[0][0]); ok("and then everything", ask_pl(&c, "TEARDOWN", "/1", 0, 0) == 200 && !media.ev && !media.time && !media.snd[0][0]);
    hang_up(&c); hang_up(&ev); hang_up(&sc); enc = 0; for (k = 0; k < 40; k++) yield();
    ok("second visit: connects", !dial(&c, 7000)); ok("  known: no pairing needed", !verify(&c)); { uint8_t junk[40] = { 20, 0 }; put(&c, junk, 38); t = sys_now(); while (!c.closed && sys_now() - t < 1500) yield(); ok("  a forged message ends the connection", c.closed); } hang_up(&c);
    udp_remove(u); phone_done = 1; for (;;) yield();
}
static void say(const char *l) { printf("    car: %s\n", l); }
static void car_pump(void *c) { ap_media_tick(&media); if (key_asked && !keys_seen && !ap_media_key(&media)) keys_seen = 1; pump(c); }
static void who(void *c, const ip_addr_t *p) { (void)c; media.phone = *p; }
int main(int n, char **a)
{
    static struct airplay ap; static struct cp_apserver srv; static struct ap_pair pair, again; FILE *f; int v; u32_t t; static char kf[80]; const char *keep = (sprintf(kf, "src/out/pc/run/pairing-%lu.bin", (unsigned long)GetCurrentProcessId()), kf); long sh, un;
    if (n < 3 || !(f = fopen(a[2], "rb")) || !(mfi = cp_mfi_local_load(a[1], cp_rng, 0))) { printf("RESULT: FAIL (files)\n"); return 1; }
    fseek(f, 0, SEEK_END); filmn = ftell(f); rewind(f); film = malloc(filmn + 8); if (fread(film, 1, filmn, f) != (size_t)filmn) return 1; fclose(f); vid = cp_video_open(800, 480, 25);
    setvbuf(stdout, 0, _IONBF, 0); remove(keep); lwip_init(); if (ap_pair_init(&pair, keep, mfi)) return 1; airplay_init(&ap, "MMI", 800, 480); ap_media_init(&media, &pair, video, 0, say); airplay_set_session(&ap, &pair, &media.ch, 25, say);
    if (cp_apserver_start(&srv, &ap, 7000, car_pump, 0)) return 1; srv.on_connect = who; carf = ConvertThreadToFiber(0); phonef = CreateFiber(1 << 20, phone, 0);
    t = sys_now(); while (!phone_done && sys_now() - t < 60000) cp_apserver_run(&srv, 1500);
    ok("the phone got to the end", phone_done); ok("the car asked the phone for the time", clock_asked); cp_video_counts(vid, &sh, &un); ok("the pictures are in the film for the video chip", sh > 40 && !un);
    ok("the pairing is kept on disk", !ap_pair_init(&again, keep, mfi) && again.nphone == 1 && !strcmp(again.id, pair.id) && !memcmp(again.pub, pair.pub, 32) && !memcmp(again.phone[0].key, phone_pub, 32)); remove(keep);
    v = bad; printf("RESULT: %s (%d checks, %d wrong)\n", v ? "FAIL" : "PASS", checks, bad); return v != 0;
}
