/*
 * Offline test for the MFi signer. Runs entirely on the PC, with no iPhone and no MMI:
 *
 *   1. load certificate.p7b + identity.pk8 from a directory (default ./Certs),
 *   2. confirm the private key matches the certificate,
 *   3. sign a 32-byte challenge digest,
 *   4. verify that signature against the public key in the certificate.
 *
 * This proves the supplied identity is cryptographically usable by our own code. It does NOT
 * prove Apple will accept it in a live session; only a real iPhone at the iAP2 step can.
 *
 *   test_mfi [DIRECTORY]
 */
#include "cp_mfi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mbedtls/ecdsa.h"
#include "mbedtls/ecp.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"

/* A trivial random source, good enough for a functional test only. The MMI build uses the
 * jitterentropy DRBG that Android Auto already carries. */
static int test_rng(void *ctx, unsigned char *out, size_t len)
{
    (void)ctx;
    while (len--)
        *out++ = (unsigned char)rand();
    return 0;
}

static unsigned char *slurp(const char *dir, const char *name, size_t *len)
{
    char path[1024];
    FILE *f;
    long n;
    unsigned char *b;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    if (!(f = fopen(path, "rb")))
        return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = malloc((size_t)n);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *len = (size_t)n;
    return b;
}

/* Verify a raw r||s signature against the public key inside identity.pk8. */
static int verify_with_key(const char *dir, const uint8_t digest[32], const uint8_t sig[64])
{
    unsigned char *key;
    size_t klen = 0;
    mbedtls_pk_context pk;
    mbedtls_ecp_group grp;
    mbedtls_mpi d, r, s;
    mbedtls_ecp_point Q;
    int rc = -1;

    if (!(key = slurp(dir, "identity.pk8", &klen)))
        return -1;
    mbedtls_pk_init(&pk);
    mbedtls_ecp_group_init(&grp);
    mbedtls_mpi_init(&d);
    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);
    mbedtls_ecp_point_init(&Q);

    if (mbedtls_pk_parse_key(&pk, key, klen, NULL, 0, test_rng, NULL) == 0 &&
        mbedtls_ecp_export(mbedtls_pk_ec(pk), &grp, &d, &Q) == 0 &&
        mbedtls_mpi_read_binary(&r, sig, 32) == 0 &&
        mbedtls_mpi_read_binary(&s, sig + 32, 32) == 0) {
        rc = mbedtls_ecdsa_verify(&grp, digest, 32, &Q, &r, &s);
    }

    mbedtls_ecp_point_free(&Q);
    mbedtls_mpi_free(&s);
    mbedtls_mpi_free(&r);
    mbedtls_mpi_free(&d);
    mbedtls_ecp_group_free(&grp);
    mbedtls_pk_free(&pk);
    free(key);
    return rc;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "Certs";
    struct cp_mfi *mfi;
    uint8_t digest[32], sig[64];
    const char *msg = "CarPlay MFi auth test";
    int fails = 0;

    srand((unsigned)time(NULL));
    printf("== MFi identity test, directory: %s\n", dir);

    mfi = cp_mfi_local_load(dir, test_rng, NULL);
    if (!mfi) {
        printf("RESULT: FAIL (could not load / key does not match certificate)\n");
        return 1;
    }
    printf("  loaded: protocol major %d, certificate %zu bytes\n", mfi->protocol_major, mfi->certificate_len);

    mbedtls_sha256((const unsigned char *)msg, strlen(msg), digest, 0);
    if (mfi->sign(mfi, digest, sig) != 0) {
        printf("  signing FAILED\n");
        fails++;
    } else {
        int v = verify_with_key(dir, digest, sig);
        printf("  signed a challenge and verified it: %s\n", v == 0 ? "ok" : "FAILED");
        if (v != 0)
            fails++;
    }

    cp_mfi_local_free(mfi);
    printf("RESULT: %s\n", fails ? "FAIL" : "PASS (identity is usable by our code; live Apple acceptance still needs a real iPhone)");
    return fails ? 1 : 0;
}
