/*
 * CarPlay session bootstrap over iAP2 (cp_carplay_session), end to end against the fake iPhone.
 * The fake completes identification + MFi authentication, then announces CarPlayAvailability; our
 * cp_carplay_start must reply with CarPlayStartSession. Proves our bootstrap plumbing and that the
 * trace sees the iPhone's message. The fake checks the literal ids, the address and the port,
 * but it is ours too: only a real iPhone proves that it accepts them.
 *
 *   test_carplay_session [CERTS_DIR]   (default ./Certs)
 */
#include "cp_iap2.h"
#include "cp_iap2_auth.h"
#include "cp_carplay_session.h"
#include "cp_iap2_msg.h"
#include "cp_mfi.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

void cp_iap2_device_io(struct cp_iap2_io *io);
void cp_iap2_device_set_certs(const char *dir);
int  cp_iap2_device_got_start_session(void);

static int test_rng(void *c, unsigned char *o, size_t l) { (void)c; while (l--) *o++ = (unsigned char)rand(); return 0; }

static int g_traced_availability;
static void trace(void *t, uint16_t id, size_t len)
{
    (void)t;
    printf("  iAP2 <= id 0x%04X (%u bytes)\n", id, (unsigned)len);
    if (id == IAP2_CarPlayAvailability) g_traced_availability = 1;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "Certs";
    struct cp_iap2_io io;
    struct cp_iap2 *link;
    struct cp_mfi *mfi;
    struct cp_carplay_target to = { "fe80::1", 7000, "02:00:00:AA:00:01", NULL, "450.14.4" };
    int rc, started, fails = 0;

    srand((unsigned)time(NULL));
    printf("== CarPlay session bootstrap (iAP2 CarPlayAvailability -> CarPlayStartSession), certs: %s\n", dir);

    mfi = cp_mfi_local_load(dir, test_rng, NULL);
    if (!mfi) { printf("RESULT: FAIL (could not load MFi identity)\n"); return 1; }

    cp_iap2_device_set_certs(dir);
    cp_iap2_device_io(&io);
    link = cp_iap2_open(&io, 500);
    if (!link) { printf("RESULT: FAIL (iAP2 link sync)\n"); cp_mfi_local_free(mfi); return 1; }

    rc = cp_iap2_authenticate(link, mfi, 3, 1000);
    printf("  authentication: %s\n", rc == 0 ? "ok" : "FAILED");
    if (rc != 0) fails++;

    started = cp_carplay_start(link, &to, trace, NULL, 2000);
    printf("  cp_carplay_start -> %d (%s)\n", started,
           started == 0 ? "StartSession after CarPlayAvailability" :
           started == 1 ? "StartSession sent proactively" : "link error");
    if (started < 0) fails++;
    if (!g_traced_availability) { printf("  FAIL: never saw CarPlayAvailability\n"); fails++; }
    if (!cp_iap2_device_got_start_session()) { printf("  FAIL: iPhone did not receive CarPlayStartSession\n"); fails++; }
    else printf("  iPhone received CarPlayStartSession -> it would now open AirPlay on :7000\n");

    cp_iap2_close(link);
    cp_mfi_local_free(mfi);
    printf("RESULT: %s\n", fails ? "FAIL" :
           "PASS (introduction and start message have the expected ids, address and port; AirPlay pairing is not part of this)");
    return fails ? 1 : 0;
}
