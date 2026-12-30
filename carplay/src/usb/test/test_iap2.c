/*
 * Offline test for the iAP2 link layer (cp_iap2): completes link synchronisation with a fake iPhone
 * and exchanges a payload on the control session. Proves our framing (SOP, length, checksums), the
 * SYN/ACK handshake, and session multiplexing are self-consistent. The byte layout against a real
 * iPhone is confirmed on the car. Exits 0 only on success.
 */
#include "cp_iap2.h"

#include <stdio.h>
#include <string.h>

void cp_iap2_fake_io(struct cp_iap2_io *io);

int main(void)
{
    struct cp_iap2_io io;
    struct cp_iap2 *h;
    const char *msg = "iAP2 control hello";
    uint8_t rx[128];
    uint8_t session = 0;
    int n, fails = 0;

    cp_iap2_fake_io(&io);
    printf("== iAP2 link layer (fake iPhone)\n");

    h = cp_iap2_open(&io, 500);
    if (!h) { printf("RESULT: FAIL (link sync)\n"); return 1; }
    printf("  link synchronised (SYN / SYN+ACK / ACK)\n");

    if (cp_iap2_send(h, CP_IAP2_CONTROL_SESSION, (const uint8_t *)msg, strlen(msg)) != 0) {
        printf("  send FAILED\n"); fails++;
    }
    n = cp_iap2_recv(h, &session, rx, sizeof rx - 1, 500);
    if (n > 0) { rx[n] = 0; printf("  control round-trip on session 0x%02x: \"%s\"\n", session, rx); }
    else { printf("  recv FAILED\n"); fails++; }
    if (n <= 0 || session != CP_IAP2_CONTROL_SESSION || strcmp((char *)rx, msg)) fails++;

    cp_iap2_close(h);
    printf("RESULT: %s\n", fails ? "FAIL" :
           "PASS (iAP2 link syncs and carries a control-session payload; identification + MFi auth next)");
    return fails ? 1 : 0;
}
