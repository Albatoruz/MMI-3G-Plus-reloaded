/*
 * Offline test for the real TLS layer (cp_tls.c). It stands two endpoints up over an in-memory
 * duplex pipe: our cp_tls client in the main thread, and a plain mbed TLS server (standing in for
 * the iPhone) in a second thread. Both authenticate with the SAME pair-record root identity
 * (RootCertificate + RootPrivateKey, from cp_pair) and verify no CA — exactly how the lockdown
 * session runs once the peer is pinned by pairing. They complete a real TLS 1.2 handshake and
 * exchange a message each way. No iPhone, no car. Exits 0 only on success.
 */
#include "cp_pair.h"
#include "cp_plist.h"
#include "cp_tls.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/pk.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"

static int seed_src(void *ctx, unsigned char *out, size_t len)
{
    static unsigned long c;
    unsigned long x = (unsigned long)time(NULL) ^ (c += 0x9e3779b9UL) ^ (unsigned long)(size_t)out;
    size_t i; (void)ctx;
    for (i = 0; i < len; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; out[i] = (unsigned char)x; }
    return 0;
}

/* one-direction byte channel */
struct chan {
    unsigned char buf[65536];
    size_t head, tail;
    pthread_mutex_t m;
    pthread_cond_t cv;
    int closed;
};
static void chan_init(struct chan *c) { c->head = c->tail = c->closed = 0; pthread_mutex_init(&c->m, NULL); pthread_cond_init(&c->cv, NULL); }
static int chan_write(struct chan *c, const unsigned char *b, size_t n)
{
    pthread_mutex_lock(&c->m);
    if (c->tail + n > sizeof c->buf) { pthread_mutex_unlock(&c->m); return -1; }
    memcpy(c->buf + c->tail, b, n); c->tail += n;
    pthread_cond_signal(&c->cv); pthread_mutex_unlock(&c->m);
    return 0;
}
static int chan_read(struct chan *c, unsigned char *b, size_t max, int timeout_ms)
{
    size_t avail; int n;
    struct timespec ts;
    pthread_mutex_lock(&c->m);
    while (c->head == c->tail && !c->closed) {
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += timeout_ms / 1000; ts.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
        if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
        if (pthread_cond_timedwait(&c->cv, &c->m, &ts) != 0) break;
    }
    avail = c->tail - c->head;
    if (avail == 0) { n = c->closed ? -1 : 0; pthread_mutex_unlock(&c->m); return n; }
    if (avail > max) avail = max;
    memcpy(b, c->buf + c->head, avail); c->head += avail;
    if (c->head == c->tail) c->head = c->tail = 0;
    n = (int)avail;
    pthread_mutex_unlock(&c->m);
    return n;
}

/* client transport: write to c2s, read from s2c */
static struct chan c2s, s2c;
static int cli_w(void *x, const uint8_t *b, size_t n) { (void)x; return chan_write(&c2s, b, n); }
static int cli_r(void *x, uint8_t *b, size_t max, int t) { (void)x; return chan_read(&s2c, b, max, t); }

/* server BIO: write to s2c, read from c2s */
static int srv_send(void *x, const unsigned char *b, size_t n) { (void)x; return chan_write(&s2c, b, n) == 0 ? (int)n : MBEDTLS_ERR_SSL_INTERNAL_ERROR; }
static int srv_recv(void *x, unsigned char *b, size_t n, uint32_t to) { int r; (void)x; r = chan_read(&c2s, b, n, to ? (int)to : 10000); return r > 0 ? r : (r == 0 ? MBEDTLS_ERR_SSL_TIMEOUT : MBEDTLS_ERR_SSL_CONN_EOF); }

static const unsigned char *g_cert, *g_key;
static size_t g_certlen, g_keylen;
static int g_srv_ok;

static void *server_thread(void *arg)
{
    mbedtls_ssl_context ssl; mbedtls_ssl_config conf; mbedtls_ctr_drbg_context drbg;
    mbedtls_x509_crt cert; mbedtls_pk_context key;
    unsigned char in[64]; int rc;
    (void)arg;
    mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&conf); mbedtls_ctr_drbg_init(&drbg);
    mbedtls_x509_crt_init(&cert); mbedtls_pk_init(&key);
    if (mbedtls_ctr_drbg_seed(&drbg, seed_src, NULL, (const unsigned char *)"srv", 3) ||
        mbedtls_x509_crt_parse(&cert, g_cert, g_certlen + 1) ||
        mbedtls_pk_parse_key(&key, g_key, g_keylen + 1, NULL, 0, mbedtls_ctr_drbg_random, &drbg) ||
        mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT))
        goto done;
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
    mbedtls_ssl_conf_min_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
    if (mbedtls_ssl_conf_own_cert(&conf, &cert, &key) || mbedtls_ssl_setup(&ssl, &conf)) goto done;
    mbedtls_ssl_set_bio(&ssl, NULL, srv_send, NULL, srv_recv);
    while ((rc = mbedtls_ssl_handshake(&ssl)) != 0)
        if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) goto done;
    rc = mbedtls_ssl_read(&ssl, in, sizeof in - 1);
    if (rc <= 0) goto done;
    in[rc] = 0;
    if (!strcmp((char *)in, "hello from the MMI")) {
        const char *w = "welcome, CarPlay";
        mbedtls_ssl_write(&ssl, (const unsigned char *)w, strlen(w));
        g_srv_ok = 1;
    }
done:
    mbedtls_ssl_close_notify(&ssl);
    mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&conf); mbedtls_ctr_drbg_free(&drbg);
    mbedtls_x509_crt_free(&cert); mbedtls_pk_free(&key);
    return NULL;
}

int main(void)
{
    mbedtls_ctr_drbg_context drbg; mbedtls_pk_context dk;
    unsigned char devpub[2048];
    struct pl *rec = NULL;
    const unsigned char *cert, *key;
    size_t cl = 0, kl = 0;
    struct cp_tls_io io; struct cp_tls *tls;
    pthread_t th;
    unsigned char reply[64];
    int fails = 0, r;

    printf("== real TLS session (client vs mbed TLS server, shared pair identity)\n");

    /* a pair record gives us the root cert + key both ends use */
    mbedtls_ctr_drbg_init(&drbg); mbedtls_pk_init(&dk);
    mbedtls_ctr_drbg_seed(&drbg, seed_src, NULL, (const unsigned char *)"dev", 3);
    if (mbedtls_pk_setup(&dk, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA)) ||
        mbedtls_rsa_gen_key(mbedtls_pk_rsa(dk), mbedtls_ctr_drbg_random, &drbg, 2048, 65537) ||
        mbedtls_pk_write_pubkey_pem(&dk, devpub, sizeof devpub) ||
        cp_pair_generate(&rec, devpub, strlen((char *)devpub), "TLS-BUID") || !rec) {
        printf("RESULT: FAIL (setup)\n"); return 1;
    }
    cert = pl_get_data(rec, "RootCertificate", &cl);
    key = pl_get_data(rec, "RootPrivateKey", &kl);
    g_cert = cert; g_certlen = cl; g_key = key; g_keylen = kl;

    chan_init(&c2s); chan_init(&s2c);
    pthread_create(&th, NULL, server_thread, NULL);

    io.write = cli_w; io.read = cli_r; io.ctx = NULL;
    tls = cp_tls_start(&io, cert, cl, key, kl, 10000);
    if (!tls) { printf("  client handshake FAILED\n"); fails++; }
    else {
        printf("  TLS 1.2 handshake ok\n");
        if (cp_tls_send(tls, (const uint8_t *)"hello from the MMI", 18) != 0) { printf("  send FAILED\n"); fails++; }
        r = cp_tls_recv(tls, reply, sizeof reply - 1, 10000);
        if (r > 0) { reply[r] = 0; printf("  secure round-trip: server said \"%s\"\n", reply); }
        else { printf("  recv FAILED\n"); fails++; }
        if (r <= 0 || strcmp((char *)reply, "welcome, CarPlay")) fails++;
    }

    pthread_join(th, NULL);
    if (!g_srv_ok) { printf("  server did not confirm the decrypted message\n"); fails++; }

    cp_tls_free(tls);
    pl_free(rec);
    mbedtls_pk_free(&dk); mbedtls_ctr_drbg_free(&drbg);
    printf("RESULT: %s\n", fails ? "FAIL" :
           "PASS (real TLS session works end to end; the live iPhone is the remaining unknown)");
    return fails ? 1 : 0;
}
