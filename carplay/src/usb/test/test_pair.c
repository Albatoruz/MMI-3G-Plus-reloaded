/* Offline test for the pairing identity. Makes a stand-in iPhone public key, generates a pair
 * record, then checks the result the way a real phone's TLS layer will: the host and device
 * certificates verify against the root, the device certificate carries the phone's public key,
 * and the record has the keys and ids. No iPhone and no car. Exits 0 only on success. */
#include "cp_pair.h"
#include "cp_plist.h"
#include "cp_pairfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/pk.h"
#include "mbedtls/rsa.h"
#include "mbedtls/x509_crt.h"

static int seed_src(void *ctx, unsigned char *out, size_t len)
{
    static unsigned long c;
    unsigned long x = (unsigned long)time(NULL) ^ (c += 0x9e3779b9UL) ^ (unsigned long)(size_t)out;
    size_t i; (void)ctx;
    for (i = 0; i < len; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; out[i] = (unsigned char)x; }
    return 0;
}

/* Parses a PEM certificate held in the record under key. */
static int load_cert(struct pl *rec, const char *key, mbedtls_x509_crt *crt)
{
    size_t len = 0;
    const unsigned char *pem = pl_get_data(rec, key, &len);
    if (!pem || !len) return -1;
    return mbedtls_x509_crt_parse(crt, pem, len + 1);   /* +1: PEM parser wants the NUL */
}

int main(void)
{
    mbedtls_ctr_drbg_context drbg;
    mbedtls_pk_context devkey;
    unsigned char devpub[2048];
    struct pl *rec = NULL;
    mbedtls_x509_crt root, host, device;
    uint32_t flags;
    int fails = 0, rc;

    printf("== pairing identity (no iPhone)\n");
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_pk_init(&devkey);
    mbedtls_x509_crt_init(&root);
    mbedtls_x509_crt_init(&host);
    mbedtls_x509_crt_init(&device);

    /* a stand-in iPhone: an RSA key; we hand its public half to the pair generator */
    mbedtls_ctr_drbg_seed(&drbg, seed_src, NULL, (const unsigned char *)"dev", 3);
    if (mbedtls_pk_setup(&devkey, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA)) ||
        mbedtls_rsa_gen_key(mbedtls_pk_rsa(devkey), mbedtls_ctr_drbg_random, &drbg, 2048, 65537) ||
        mbedtls_pk_write_pubkey_pem(&devkey, devpub, sizeof devpub)) {
        printf("RESULT: FAIL (could not make the stand-in device key)\n");
        return 1;
    }

    rc = cp_pair_generate(&rec, devpub, strlen((char *)devpub), "TEST-BUID-0001");
    if (rc != 0 || !rec) { printf("RESULT: FAIL (pair record generation rc=%d)\n", rc); return 1; }
    printf("  pair record generated\n");

    if (load_cert(rec, "RootCertificate", &root) || load_cert(rec, "HostCertificate", &host) ||
        load_cert(rec, "DeviceCertificate", &device)) {
        printf("  FAIL: a certificate did not parse\n"); fails++;
    } else {
        if (mbedtls_x509_crt_verify(&host, &root, NULL, NULL, &flags, NULL, NULL) == 0)
            printf("  host certificate verifies against the root: ok\n");
        else { printf("  host certificate FAILED to verify (0x%x)\n", flags); fails++; }

        if (mbedtls_x509_crt_verify(&device, &root, NULL, NULL, &flags, NULL, NULL) == 0)
            printf("  device certificate verifies against the root: ok\n");
        else { printf("  device certificate FAILED to verify (0x%x)\n", flags); fails++; }

        /* the device certificate must carry the phone's public key */
        {
            unsigned char a[1024], b[1024];
            int la = mbedtls_pk_write_pubkey_der(&devkey, a, sizeof a);
            int lb = mbedtls_pk_write_pubkey_der(&device.pk, b, sizeof b);
            if (la > 0 && la == lb && memcmp(a + sizeof a - la, b + sizeof b - lb, la) == 0)
                printf("  device certificate carries the phone's public key: ok\n");
            else { printf("  device certificate public key MISMATCH\n"); fails++; }
        }
    }

    /* the record must carry the private keys and ids */
    {
        size_t l1 = 0, l2 = 0;
        const char *buid = pl_get_string(rec, "SystemBUID"), *hid = pl_get_string(rec, "HostID");
        if (!pl_get_data(rec, "RootPrivateKey", &l1) || !l1) { printf("  missing RootPrivateKey\n"); fails++; }
        if (!pl_get_data(rec, "HostPrivateKey", &l2) || !l2) { printf("  missing HostPrivateKey\n"); fails++; }
        if (!hid || strlen(hid) != 36) { printf("  bad HostID\n"); fails++; }
        if (!buid || strcmp(buid, "TEST-BUID-0001")) { printf("  bad SystemBUID\n"); fails++; }
        if (!fails) printf("  record has both private keys, HostID %s, SystemBUID %s\n", hid, buid);
    }

    /* kept in a file: the same again; half a file or none is not taken */
    {
        char p[80]; struct pl *b; size_t l1 = 0, l2 = 0, n1, n2; const unsigned char *k1 = pl_get_data(rec, "RootPrivateKey", &l1), *k2; FILE *f;
        snprintf(p, sizeof p, "trust-test-%u-%u.xml", (unsigned)time(NULL), (unsigned)(size_t)&p % 99991u ^ (unsigned)getpid());
        if (cp_pairfile_load(p) || cp_pairfile_load("")) { printf("  a file that is not there was taken\n"); fails++; }
        if (cp_pairfile_save(p, rec) || cp_pairfile_save(p, rec)) { printf("  trust not saved\n"); fails++; }
        b = cp_pairfile_load(p); k2 = b ? pl_get_data(b, "RootPrivateKey", &l2) : 0;
        { char *x = pl_to_xml(rec, &n1), *y = b ? pl_to_xml(b, &n2) : 0; if (!k1 || !k2 || l1 != l2 || memcmp(k1, k2, l1) || !y || strcmp(x, y)) { printf("  trust came back different\n"); fails++; } else printf("  trust kept in a file and read again: ok\n"); free(x); free(y); }
        pl_free(b);
        if ((f = fopen(p, "r+b")) != 0) { fseek(f, 300, SEEK_SET); fwrite("<<<<<<<<", 1, 8, f); fclose(f); f = fopen(p, "wb"); fwrite("<plist><dict><key>HostID</key>", 1, 30, f); fclose(f); }
        if ((b = cp_pairfile_load(p)) != 0) { printf("  half a file was taken\n"); fails++; pl_free(b); }
        remove(p);
    }

    pl_free(rec);
    mbedtls_x509_crt_free(&root); mbedtls_x509_crt_free(&host); mbedtls_x509_crt_free(&device);
    mbedtls_pk_free(&devkey); mbedtls_ctr_drbg_free(&drbg);
    printf("RESULT: %s\n", fails ? "FAIL" :
           "PASS (pairing identity is valid; the iPhone's Trust prompt still needs the car)");
    return fails ? 1 : 0;
}
