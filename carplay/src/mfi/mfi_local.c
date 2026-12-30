/*
 * File-backed MFi identity (protocol 3, P-256 ECDSA), built on mbed TLS.
 *
 * Loads identity.pk8 (unencrypted PKCS#8 DER) and certificate.p7b, confirms the private key
 * matches the public key carried in the certificate, and signs 32-byte challenge digests as
 * raw r || s. The key/cert match is done the way the BMW CIC project does it: derive the
 * public point from the private key and search for those bytes inside the certificate, so we
 * never have to parse PKCS#7 just to compare two keys.
 *
 * READ-ONLY towards everything else: it only reads the two files in the given directory.
 */
#include "cp_mfi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mbedtls/ecdsa.h"
#include "mbedtls/ecp.h"
#include "mbedtls/error.h"
#include "mbedtls/pk.h"

struct mfi_local {
    struct cp_mfi base;
    uint8_t *certificate;      /* owns base.certificate */
    unsigned char *key_der;    /* the raw identity.pk8 bytes */
    mbedtls_ecp_group grp;     /* P-256, kept for signing */
    mbedtls_mpi d;             /* the private scalar, kept for signing */
    cp_mfi_rng rng;
    void *rng_ctx;
};

/* Reads a whole file into a freshly malloc'd buffer. Returns NULL on any error. */
static unsigned char *read_file(const char *dir, const char *name, size_t *out_len)
{
    char path[1024];
    FILE *f;
    long n;
    unsigned char *buf;

    if ((size_t)snprintf(path, sizeof path, "%s/%s", dir, name) >= sizeof path)
        return NULL;
    if (!(f = fopen(path, "rb")))
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    if (!(buf = malloc((size_t)n ? (size_t)n : 1))) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_len = (size_t)n;
    return buf;
}

/* Finds the byte string needle inside haystack (no memmem on every platform). */
static int contains(const uint8_t *hay, size_t hlen, const uint8_t *needle, size_t nlen)
{
    size_t i;
    if (nlen == 0 || hlen < nlen)
        return 0;
    for (i = 0; i + nlen <= hlen; i++)
        if (hay[i] == needle[0] && memcmp(hay + i, needle, nlen) == 0)
            return 1;
    return 0;
}

static int local_sign(struct cp_mfi *mfi, const uint8_t digest[32], uint8_t signature[64])
{
    struct mfi_local *m = (struct mfi_local *)mfi;
    mbedtls_mpi r, s;
    int rc;

    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);
    rc = mbedtls_ecdsa_sign(&m->grp, &r, &s, &m->d, digest, 32, m->rng, m->rng_ctx);
    if (rc == 0)
        rc = mbedtls_mpi_write_binary(&r, signature, 32);
    if (rc == 0)
        rc = mbedtls_mpi_write_binary(&s, signature + 32, 32);
    mbedtls_mpi_free(&r);
    mbedtls_mpi_free(&s);
    return rc;
}

struct cp_mfi *cp_mfi_local_load(const char *directory, cp_mfi_rng rng, void *rng_ctx)
{
    struct mfi_local *m;
    size_t cert_len = 0, key_len = 0;
    mbedtls_pk_context pk;
    mbedtls_ecp_keypair *kp;
    mbedtls_ecp_point Q;
    unsigned char pub[65];
    size_t pub_len = 0;
    int rc;

    if (!directory || !rng)
        return NULL;
    if (!(m = calloc(1, sizeof *m)))
        return NULL;
    mbedtls_ecp_group_init(&m->grp);
    mbedtls_mpi_init(&m->d);
    mbedtls_ecp_point_init(&Q);
    mbedtls_pk_init(&pk);
    m->rng = rng;
    m->rng_ctx = rng_ctx;

    m->certificate = read_file(directory, "certificate.p7b", &cert_len);
    m->key_der = read_file(directory, "identity.pk8", &key_len);
    if (!m->certificate) {
        fprintf(stderr, "mfi: no certificate.p7b in %s\n", directory);
        goto fail;
    }
    if (!m->key_der) {
        fprintf(stderr, "mfi: no identity.pk8 in %s\n", directory);
        goto fail;
    }

    rc = mbedtls_pk_parse_key(&pk, m->key_der, key_len, NULL, 0, rng, rng_ctx);
    if (rc != 0) {
        fprintf(stderr, "mfi: identity.pk8 is not an unencrypted PKCS#8 key (-0x%04x)\n", (unsigned)-rc);
        goto fail;
    }
    if (mbedtls_pk_get_type(&pk) != MBEDTLS_PK_ECKEY) {
        fprintf(stderr, "mfi: identity.pk8 is not an EC key\n");
        goto fail;
    }
    kp = mbedtls_pk_ec(pk);
    /* copy the curve, private scalar and public point out of the opaque keypair */
    rc = mbedtls_ecp_export(kp, &m->grp, &m->d, &Q);
    if (rc != 0) {
        fprintf(stderr, "mfi: cannot read the key (-0x%04x)\n", (unsigned)-rc);
        goto fail;
    }
    if (m->grp.id != MBEDTLS_ECP_DP_SECP256R1) {
        fprintf(stderr, "mfi: the key is not on the P-256 curve\n");
        goto fail;
    }
    rc = mbedtls_ecp_point_write_binary(&m->grp, &Q, MBEDTLS_ECP_PF_UNCOMPRESSED, &pub_len, pub, sizeof pub);
    if (rc != 0 || pub_len != sizeof pub) {
        fprintf(stderr, "mfi: cannot derive the public key (-0x%04x)\n", (unsigned)-rc);
        goto fail;
    }
    /* the certificate must carry this public key (0x04 || X || Y, 65 bytes) */
    if (!contains(m->certificate, cert_len, pub, pub_len)) {
        fprintf(stderr, "mfi: identity.pk8 does not match the key in certificate.p7b\n");
        goto fail;
    }

    m->base.certificate = m->certificate;
    m->base.certificate_len = cert_len;
    m->base.protocol_major = 3;
    m->base.sign = local_sign;

    mbedtls_ecp_point_free(&Q);
    mbedtls_pk_free(&pk);
    fprintf(stderr, "mfi: loaded identity from %s (certificate %zu bytes, key matches)\n", directory, cert_len);
    return &m->base;

fail:
    mbedtls_ecp_point_free(&Q);
    mbedtls_pk_free(&pk);
    cp_mfi_local_free(&m->base);
    return NULL;
}

void cp_mfi_local_free(struct cp_mfi *mfi)
{
    struct mfi_local *m = (struct mfi_local *)mfi;
    if (!m)
        return;
    mbedtls_ecp_group_free(&m->grp);
    mbedtls_mpi_free(&m->d);
    if (m->key_der) {
        /* the private key is secret: wipe it before freeing */
        memset(m->key_der, 0, 1);
        free(m->key_der);
    }
    free(m->certificate);
    free(m);
}
