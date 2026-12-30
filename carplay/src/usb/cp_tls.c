/*
 * The real TLS session for lockdown (see cp_tls.h): an mbed TLS 1.2 client carried over a plugged-in
 * byte transport (the usbmux connection on the MMI). It presents the pair record's root identity
 * (RootCertificate + RootPrivateKey) as its own certificate; the iPhone is the TLS server and is
 * already pinned by pairing, so we do not verify a CA (authmode NONE) — this is a confidentiality
 * layer over an already-trusted peer, matching how the BMW project and libimobiledevice run it.
 *
 * Our own code on mbed TLS. Randomness is a caller-style seed (jitterentropy on the MMI, as Android
 * Auto); no platform entropy is used.
 */
#include "cp_tls.h"
#include "../cp_note.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/pk.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"

#include "cp_entropy.h"   /* jitterentropy on the MMI, dev fallback on PC */

struct cp_tls {
    struct cp_tls_io io;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_x509_crt cert;
    mbedtls_pk_context key;
    int timeout_ms;
};

/* mbed TLS BIO glue onto cp_tls_io. */
static int bio_send(void *ctx, const unsigned char *buf, size_t len)
{
    struct cp_tls *t = ctx;
    return t->io.write(t->io.ctx, buf, len) == 0 ? (int)len : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}
static int bio_recv_to(void *ctx, unsigned char *buf, size_t len, uint32_t timeout)
{
    struct cp_tls *t = ctx;
    int r = t->io.read(t->io.ctx, buf, len, timeout ? (int)timeout : t->timeout_ms);
    if (r > 0) return r;
    if (r == 0) return MBEDTLS_ERR_SSL_TIMEOUT;        /* let the handshake retry */
    return MBEDTLS_ERR_SSL_CONN_EOF;
}

struct cp_tls *cp_tls_start(const struct cp_tls_io *io, const unsigned char *cert, size_t cert_len,
                            const unsigned char *key, size_t key_len, int timeout_ms)
{
    struct cp_tls *t;
    const char *at = "random numbers";
    int rc;
    if (!io || !io->write || !io->read) return NULL;
    t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->io = *io;
    t->timeout_ms = timeout_ms > 0 ? timeout_ms : 10000;
    mbedtls_ssl_init(&t->ssl);
    mbedtls_ssl_config_init(&t->conf);
    mbedtls_ctr_drbg_init(&t->drbg);
    mbedtls_x509_crt_init(&t->cert);
    mbedtls_pk_init(&t->key);

    rc = mbedtls_ctr_drbg_seed(&t->drbg, cp_entropy, NULL, (const unsigned char *)"cp-tls", 6);
    if (rc) goto fail;
    /* PEM buffers must include the terminating NUL in the length mbed TLS is given. */
    at = "our certificate"; rc = mbedtls_x509_crt_parse(&t->cert, cert, cert_len + 1);
    if (rc) goto fail;
    at = "our key"; rc = mbedtls_pk_parse_key(&t->key, key, key_len + 1, NULL, 0, mbedtls_ctr_drbg_random, &t->drbg);
    if (rc) goto fail;

    at = "settings"; rc = mbedtls_ssl_config_defaults(&t->conf, MBEDTLS_SSL_IS_CLIENT,
                                     MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    if (rc) goto fail;
    mbedtls_ssl_conf_authmode(&t->conf, MBEDTLS_SSL_VERIFY_NONE);   /* peer pinned by pairing */
    mbedtls_ssl_conf_rng(&t->conf, mbedtls_ctr_drbg_random, &t->drbg);
    mbedtls_ssl_conf_min_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_2);
    rc = mbedtls_ssl_conf_own_cert(&t->conf, &t->cert, &t->key);
    if (rc) goto fail;

    rc = mbedtls_ssl_setup(&t->ssl, &t->conf);
    if (rc) goto fail;
    mbedtls_ssl_set_bio(&t->ssl, t, bio_send, NULL, bio_recv_to);

    at = "handshake";
    while ((rc = mbedtls_ssl_handshake(&t->ssl)) != 0)
        if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) goto fail;
    cp_note("TLS: up, %s", mbedtls_ssl_get_ciphersuite(&t->ssl));
    return t;

fail:
    cp_note("TLS: failed at %s, code -0x%04x", at, (unsigned)-rc);
    cp_tls_free(t);
    return NULL;
}

int cp_tls_send(struct cp_tls *t, const uint8_t *buf, size_t len)
{
    size_t off = 0;
    if (!t) return -1;
    while (off < len) {
        int r = mbedtls_ssl_write(&t->ssl, buf + off, len - off);
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (r <= 0) return -1;
        off += (size_t)r;
    }
    return 0;
}

int cp_tls_recv(struct cp_tls *t, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    int r;
    if (!t) return -1;
    if (timeout_ms > 0) t->timeout_ms = timeout_ms;      /* bio_recv_to waits this long */
    do {
        r = mbedtls_ssl_read(&t->ssl, buf, maxlen);
    } while (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE);
    if (r > 0) return r;
    if (r == MBEDTLS_ERR_SSL_TIMEOUT) return 0;
    return -1;
}

void cp_tls_free(struct cp_tls *t)
{
    if (!t) return;
    mbedtls_ssl_free(&t->ssl);
    mbedtls_ssl_config_free(&t->conf);
    mbedtls_ctr_drbg_free(&t->drbg);
    mbedtls_x509_crt_free(&t->cert);
    mbedtls_pk_free(&t->key);
    free(t);
}
