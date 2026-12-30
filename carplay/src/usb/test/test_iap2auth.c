/*
 * End-to-end offline test of iAP2 identification + authentication with the real MFi identity:
 * our accessory side (cp_iap2 + cp_iap2_auth + src/mfi) against a fake iPhone that drives the
 * message sequence and VERIFIES our signature. Proves identification completes and that our MFi
 * signer produces a response the matching public key accepts. It does NOT prove Apple accepts the
 * identity in a live session; only a real iPhone on the car can.
 *
 *   test_iap2auth [CERTS_DIR]   (default ./Certs)
 */
#include "cp_iap2.h"
#include "cp_iap2_auth.h"
#include "cp_mfi.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

void cp_iap2_device_io(struct cp_iap2_io *io);
void cp_iap2_device_set_certs(const char *dir);

static int test_rng(void *c, unsigned char *o, size_t l) { (void)c; while (l--) *o++ = (unsigned char)rand(); return 0; }

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "Certs";
    struct cp_iap2_io io;
    struct cp_iap2 *link;
    struct cp_mfi *mfi;
    int rc;

    srand((unsigned)time(NULL));
    printf("== iAP2 identification + MFi authentication, certs: %s\n", dir);

    mfi = cp_mfi_local_load(dir, test_rng, NULL);
    if (!mfi) { printf("RESULT: FAIL (could not load MFi identity)\n"); return 1; }

    cp_iap2_device_set_certs(dir);
    cp_iap2_device_io(&io);

    link = cp_iap2_open(&io, 500);
    if (!link) { printf("RESULT: FAIL (iAP2 link sync)\n"); cp_mfi_local_free(mfi); return 1; }
    printf("  link up; running identification + authentication...\n");

    rc = cp_iap2_authenticate(link, mfi, 3, 1000);
    printf("  authentication result: %s\n", rc == 0 ? "SUCCEEDED (iPhone verified our signature)" : "FAILED");

    cp_iap2_close(link);
    cp_mfi_local_free(mfi);
    printf("RESULT: %s\n", rc == 0 ? "PASS (full iAP2 auth with the real MFi identity; the car is the only thing left to confirm Apple accepts it)" : "FAIL");
    return rc == 0 ? 0 : 1;
}
