/* AA frame layer + TLS 1.2 client (mbed TLS 3.6) over memory buffers.
 * frame = ch u8 | flags u8 | size u16 BE | [total u32 BE when FIRST only] | payload
 * After AUTH_COMPLETE every frame payload is a separately encrypted TLS record (aasdk / CIC layout). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aa.h"
#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#include "mbedtls/error.h"

#define RXCAP (256 * 1024)
#define MSGCAP (1024 * 1024)

static aa_transport_t *T;
static unsigned char rx[RXCAP];
static size_t rxn;
static unsigned char *part[CH_MAX];      /* reassembly buffer per channel */
static size_t partn[CH_MAX];
static unsigned char *outmsg;            /* last returned message */

/* TLS */
static int enc;
static mbedtls_ssl_context ssl;
static mbedtls_ssl_config cfg;
static mbedtls_entropy_context ent;
static mbedtls_ctr_drbg_context rng;
static mbedtls_x509_crt crt;
static mbedtls_pk_context key;
static unsigned char tin[65536]; static size_t tin_r, tin_w;
static unsigned char tout[65536]; static size_t tout_n;
static int tls_ready;

#ifdef AA_OWN_ENTROPY
int aa_entropy(void *data, unsigned char *out, size_t len, size_t *olen);   /* entropy_qnx.c */
#endif

static int bio_send(void *c, const unsigned char *b, size_t n)
{
    (void)c;
    if (tout_n + n > sizeof tout) n = sizeof tout - tout_n;
    if (!n) return MBEDTLS_ERR_SSL_WANT_WRITE;
    memcpy(tout + tout_n, b, n); tout_n += n;
    return (int)n;
}
static int bio_recv(void *c, unsigned char *b, size_t n)
{
    size_t av = tin_w - tin_r;
    (void)c;
    if (!av) return MBEDTLS_ERR_SSL_WANT_READ;
    if (n > av) n = av;
    memcpy(b, tin + tin_r, n); tin_r += n;
    if (tin_r == tin_w) tin_r = tin_w = 0;
    return (int)n;
}
static void tin_push(const unsigned char *p, size_t n)
{
    if (tin_r) { memmove(tin, tin + tin_r, tin_w - tin_r); tin_w -= tin_r; tin_r = 0; }
    if (tin_w + n > sizeof tin) n = sizeof tin - tin_w;
    memcpy(tin + tin_w, p, n); tin_w += n;
}

int aa_link_init(aa_transport_t *t)
{
    int i;
    T = t; rxn = 0; enc = 0; tin_r = tin_w = tout_n = 0;
    for (i = 0; i < CH_MAX; ++i) {
        if (!part[i]) part[i] = (unsigned char *)malloc(MSGCAP);
        if (!part[i]) return -1;
        partn[i] = 0;
    }
    if (!outmsg) outmsg = (unsigned char *)malloc(MSGCAP);
    return outmsg ? 0 : -1;
}

void aa_link_free(void)
{
    if (tls_ready) { mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&cfg); tls_ready = 0; }    /* random source and certificate stay for the next session */
    enc = 0;
}

static int put_frame(int ch, int flags, const unsigned char *p, size_t n)
{
    static unsigned char f[4 + 65536];
    if (n > 65535) return -1;
    f[0] = (unsigned char)ch; f[1] = (unsigned char)flags;
    f[2] = (unsigned char)(n >> 8); f[3] = (unsigned char)n;
    memcpy(f + 4, p, n);
    return T->send(T->ctx, f, (int)(4 + n)) == (int)(4 + n) ? 0 : -1;
}

int aa_send(int ch, int msgid, const void *body, size_t n, int control)
{
    static unsigned char m[16384 + 2];
    int flags = F_COMPLETE | (control ? F_CONTROL : 0);
    if (n > 16384) return -1;
    m[0] = (unsigned char)(msgid >> 8); m[1] = (unsigned char)msgid;
    if (n) memcpy(m + 2, body, n);
    if (!enc) return put_frame(ch, flags, m, n + 2);
    {
        int w = mbedtls_ssl_write(&ssl, m, n + 2);
        int r;
        if (w != (int)(n + 2)) { aa_log("ssl_write %d", w); return -1; }
        r = put_frame(ch, flags | F_ENC, tout, tout_n);
        tout_n = 0;
        return r;
    }
}

/* parse complete frames from rx; returns 1 with a message, 0 need more data, <0 error */
static int take_frame(aa_msg_t *m)
{
    while (rxn >= 4) {
        int ch = rx[0], fl = rx[1];
        size_t sz = ((size_t)rx[2] << 8) | rx[3];
        size_t hdr = ((fl & F_COMPLETE) == F_FIRST) ? 8 : 4;
        unsigned char *buf;
        if (rxn < hdr + sz) return 0;
        if (ch >= CH_MAX) { aa_log("frame on unknown channel %d dropped", ch); goto consume; }
        buf = part[ch];
        if ((fl & F_COMPLETE) == F_FIRST || (fl & F_COMPLETE) == F_COMPLETE) partn[ch] = 0;
        if (fl & F_ENC) {
            if (!enc) { aa_log("encrypted frame before TLS dropped"); goto consume; }
            tin_push(rx + hdr, sz);
            for (;;) {
                int r = mbedtls_ssl_read(&ssl, buf + partn[ch], MSGCAP - partn[ch]);
                if (r > 0) { partn[ch] += (size_t)r; continue; }
                if (r == MBEDTLS_ERR_SSL_WANT_READ) break;
                { char e[100]; mbedtls_strerror(r, e, sizeof e); aa_log("decrypt -0x%04x %s", -r, e); }
                return -4;
            }
        } else {
            if (partn[ch] + sz > MSGCAP) { aa_log("message too large on ch %d", ch); return -2; }
            memcpy(buf + partn[ch], rx + hdr, sz);
            partn[ch] += sz;
        }
        memmove(rx, rx + hdr + sz, rxn - hdr - sz);
        rxn -= hdr + sz;
        if ((fl & F_LAST) && partn[ch] >= 2) {
            memcpy(outmsg, buf, partn[ch]);
            m->ch = ch; m->flags = fl; m->id = (outmsg[0] << 8) | outmsg[1];
            m->body = outmsg + 2; m->n = partn[ch] - 2;
            partn[ch] = 0;
            return 1;
        }
        continue;
consume:
        memmove(rx, rx + hdr + sz, rxn - hdr - sz);
        rxn -= hdr + sz;
    }
    return 0;
}

int aa_recv(aa_msg_t *m, int timeout_ms)
{
    double end = aa_uptime() + timeout_ms / 1000.0;
    for (;;) {
        int r = take_frame(m);
        if (r) return r;
        {
            double left = end - aa_uptime();
            int slice = left <= 0 ? 0 : (int)(left * 1000) + 1;
            if (slice > 100) slice = 100;
            r = T->recv(T->ctx, rx + rxn, (int)(sizeof rx - rxn), slice < 1 ? 1 : slice);
            if (r < 0) return -1;
            rxn += (size_t)r;
            if (r == 0 && aa_uptime() >= end) return 0;
        }
    }
}

static int verify_any(void *p, mbedtls_x509_crt *c, int depth, uint32_t *flags)
{
    char subj[160];
    (void)p;
    mbedtls_x509_dn_gets(subj, sizeof subj, &c->subject);
    aa_log("phone certificate depth %d flags 0x%x: %s (accepted, not verified)", depth, (unsigned)*flags, subj);
    *flags = 0;
    return 0;
}

/* Random source and certificate once, at the start: shortly after power-on this took 15 s and the phone gave up waiting (car, 2026-12-24) */
int aa_tls_prepare(const char *crt_path, const char *key_path)
{
    static int done; char e[100]; int rc; double t = aa_uptime();
    if (done) return 0;
    mbedtls_entropy_init(&ent); mbedtls_ctr_drbg_init(&rng);
    mbedtls_x509_crt_init(&crt); mbedtls_pk_init(&key);
#ifdef AA_OWN_ENTROPY
    mbedtls_entropy_add_source(&ent, aa_entropy, 0, 32, MBEDTLS_ENTROPY_SOURCE_STRONG);
#endif
    if ((rc = mbedtls_ctr_drbg_seed(&rng, mbedtls_entropy_func, &ent, (const unsigned char *)"aa-hu", 5))) {
        aa_log("random seed failed -0x%04x", -rc); goto bad;
    }
    if ((rc = mbedtls_x509_crt_parse_file(&crt, crt_path))) {
        mbedtls_strerror(rc, e, sizeof e); aa_log("head-unit certificate %s: -0x%04x %s", crt_path, -rc, e); goto bad;
    }
    if ((rc = mbedtls_pk_parse_keyfile(&key, key_path, 0, mbedtls_ctr_drbg_random, &rng))) {
        mbedtls_strerror(rc, e, sizeof e); aa_log("head-unit key %s: -0x%04x %s", key_path, -rc, e); goto bad;
    }
    {   char subj[160]; mbedtls_x509_dn_gets(subj, sizeof subj, &crt.subject); aa_log("head-unit certificate: %s (ready in %.1f s)", subj, aa_uptime() - t); }
    done = 1; return 0;
bad:
    mbedtls_pk_free(&key); mbedtls_x509_crt_free(&crt); mbedtls_ctr_drbg_free(&rng); mbedtls_entropy_free(&ent);
    return -1;
}

int aa_tls_handshake(const char *crt_path, const char *key_path)
{
    static const int suites[] = { MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
                                  MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
                                  MBEDTLS_TLS_RSA_WITH_AES_128_GCM_SHA256,
                                  MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA, 0 };
    char e[100];
    int rc, i;
    aa_msg_t m;
    if (aa_tls_prepare(crt_path, key_path)) return -1;
    mbedtls_ssl_config_init(&cfg); mbedtls_ssl_init(&ssl);
    tls_ready = 1;
    mbedtls_ssl_config_defaults(&cfg, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    mbedtls_ssl_conf_min_tls_version(&cfg, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&cfg, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_authmode(&cfg, MBEDTLS_SSL_VERIFY_OPTIONAL);
    mbedtls_ssl_conf_verify(&cfg, verify_any, 0);
    mbedtls_ssl_conf_rng(&cfg, mbedtls_ctr_drbg_random, &rng);
    mbedtls_ssl_conf_ciphersuites(&cfg, suites);
    if ((rc = mbedtls_ssl_conf_own_cert(&cfg, &crt, &key))) { aa_log("own cert -0x%04x", -rc); return -1; }
    if ((rc = mbedtls_ssl_setup(&ssl, &cfg))) { aa_log("ssl setup -0x%04x", -rc); return -1; }
    mbedtls_ssl_set_bio(&ssl, 0, bio_send, bio_recv, 0);
    for (i = 0; i < 60; ++i) {
        rc = mbedtls_ssl_handshake(&ssl);
        if (tout_n) {
            aa_log("tx SSL_HANDSHAKE %u bytes", (unsigned)tout_n);
            if (aa_send(CH_CONTROL, 3, tout, tout_n, 0)) return -1;
            tout_n = 0;
        }
        if (rc == 0) break;
        if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) {
            mbedtls_strerror(rc, e, sizeof e);
            aa_log("TLS failed -0x%04x %s (phone rejected the head-unit certificate?)", -rc, e);
            return -1;
        }
        if (rc == MBEDTLS_ERR_SSL_WANT_READ) {
            int r = aa_recv(&m, 8000);
            if (r != 1) { aa_log("TLS: no answer from the phone (%d)", r); return -1; }
            if (m.id == 3) { aa_log("rx SSL_HANDSHAKE %u bytes", (unsigned)m.n); tin_push(m.body, m.n); }
            else aa_log("rx during TLS: msg 0x%04x", m.id);
        }
    }
    if (rc != 0) { aa_log("TLS did not finish"); return -1; }
    aa_log("TLS OK %s %s", mbedtls_ssl_get_version(&ssl), mbedtls_ssl_get_ciphersuite(&ssl));
    return 0;
}

void aa_tls_on(void) { enc = 1; }
