/* lockdown pairing-record generation. See cp_pair.h. Our own code, built on mbed TLS. */
#include "cp_pair.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/pk.h"
#include "mbedtls/rsa.h"
#include "mbedtls/x509_crt.h"

#include "cp_entropy.h"   /* jitterentropy on the MMI, dev fallback on PC */

#define ROOT_NAME   "CN=MMI CarPlay Root"
#define HOST_NAME   "CN=MMI CarPlay Host"
#define DEVICE_NAME "CN=MMI CarPlay Device"

static void uuid(mbedtls_ctr_drbg_context *drbg, char out[37])
{
    unsigned char r[16];
    mbedtls_ctr_drbg_random(drbg, r, sizeof r);
    r[6] = (unsigned char)((r[6] & 0x0f) | 0x40);
    r[8] = (unsigned char)((r[8] & 0x3f) | 0x80);
    snprintf(out, 37, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
             r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10], r[11], r[12], r[13], r[14], r[15]);
}

static int make_rsa(mbedtls_pk_context *pk, mbedtls_ctr_drbg_context *drbg)
{
    int rc = mbedtls_pk_setup(pk, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA));
    return rc ? rc : mbedtls_rsa_gen_key(mbedtls_pk_rsa(*pk), mbedtls_ctr_drbg_random, drbg, 2048, 65537);
}

/* One PEM certificate for subject (named), signed by issuer (always the root). */
static int make_cert(mbedtls_pk_context *subject, const char *subject_name, mbedtls_pk_context *issuer,
                     int ca, mbedtls_ctr_drbg_context *drbg, unsigned char *out, size_t size)
{
    mbedtls_x509write_cert crt;
    unsigned char serial = 1;              /* 0 is rejected, as in libimobiledevice */
    char from[16], until[16];
    time_t now = time(NULL), later = now + 10L * 365 * 24 * 3600;
    struct tm *tm;
    int rc;
    tm = gmtime(&now);  strftime(from, sizeof from, "%Y%m%d%H%M%S", tm);
    tm = gmtime(&later); strftime(until, sizeof until, "%Y%m%d%H%M%S", tm);
    mbedtls_x509write_crt_init(&crt);
    mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&crt, subject);
    mbedtls_x509write_crt_set_issuer_key(&crt, issuer);
    if ((rc = mbedtls_x509write_crt_set_subject_name(&crt, subject_name)) == 0 &&
        (rc = mbedtls_x509write_crt_set_issuer_name(&crt, ROOT_NAME)) == 0 &&
        (rc = mbedtls_x509write_crt_set_serial_raw(&crt, &serial, 1)) == 0 &&
        (rc = mbedtls_x509write_crt_set_validity(&crt, from, until)) == 0 &&
        (rc = mbedtls_x509write_crt_set_basic_constraints(&crt, ca, ca ? 0 : -1)) == 0 &&
        (rc = mbedtls_x509write_crt_set_subject_key_identifier(&crt)) == 0 &&
        (ca || (rc = mbedtls_x509write_crt_set_key_usage(
                    &crt, MBEDTLS_X509_KU_DIGITAL_SIGNATURE | MBEDTLS_X509_KU_KEY_ENCIPHERMENT)) == 0))
        rc = mbedtls_x509write_crt_pem(&crt, out, size, mbedtls_ctr_drbg_random, drbg);
    mbedtls_x509write_crt_free(&crt);
    return rc;
}

static int data_item(struct pl *d, const char *key, const unsigned char *pem)
{
    struct pl *v = pl_data(pem, strlen((const char *)pem));
    return v ? pl_set(d, key, v) : -1;
}

int cp_pair_generate(struct pl **out, const unsigned char *device_pubkey_pem, size_t len,
                     const char *system_buid)
{
    mbedtls_ctr_drbg_context drbg;
    mbedtls_pk_context root, host, device;
    unsigned char *pem = malloc(8192), *dev = malloc(len + 1);
    struct pl *d = pl_dict();
    char host_id[37];
    int rc = -1;

    if (out) *out = NULL;
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_pk_init(&root);
    mbedtls_pk_init(&host);
    mbedtls_pk_init(&device);
    if (!pem || !dev || !d) goto done;
    memcpy(dev, device_pubkey_pem, len);
    dev[len] = 0;

    if ((rc = mbedtls_ctr_drbg_seed(&drbg, cp_entropy, NULL, (const unsigned char *)"cp-pair", 7)) ||
        (rc = mbedtls_pk_parse_public_key(&device, dev, len + 1)) ||
        (rc = make_rsa(&root, &drbg)) ||
        (rc = make_rsa(&host, &drbg)) ||
        (rc = make_cert(&root, ROOT_NAME, &root, 1, &drbg, pem, 8192)) || data_item(d, "RootCertificate", pem) ||
        (rc = make_cert(&host, HOST_NAME, &root, 0, &drbg, pem, 8192)) || data_item(d, "HostCertificate", pem) ||
        (rc = make_cert(&device, DEVICE_NAME, &root, 0, &drbg, pem, 8192)) || data_item(d, "DeviceCertificate", pem) ||
        (rc = mbedtls_pk_write_key_pem(&root, pem, 8192)) || data_item(d, "RootPrivateKey", pem) ||
        (rc = mbedtls_pk_write_key_pem(&host, pem, 8192)) || data_item(d, "HostPrivateKey", pem)) {
        if (rc == 0) rc = -1;              /* a data_item failed */
        goto done;
    }
    uuid(&drbg, host_id);
    if (pl_set(d, "HostID", pl_string(host_id)) || pl_set(d, "SystemBUID", pl_string(system_buid))) { rc = -1; goto done; }
    if (out) { *out = d; d = NULL; }
    rc = 0;
done:
    pl_free(d);
    free(pem);
    free(dev);
    mbedtls_pk_free(&root);
    mbedtls_pk_free(&host);
    mbedtls_pk_free(&device);
    mbedtls_ctr_drbg_free(&drbg);
    return rc;
}
