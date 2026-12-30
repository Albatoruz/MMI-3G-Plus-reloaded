/*
 * Offline test for the CarKit service channel (cp_carkit): opens a second usbmux connection to a
 * service port on the fake iPhone and exchanges bytes over it (the clear path). This proves the
 * channel plumbing and that a fresh connection opens on an arbitrary port. The TLS variant uses
 * the same cp_tls proven end to end in test_tls; the full second-TLS over the mux is confirmed on
 * the car (there is no TLS-speaking fake here). Exits 0 only on success.
 */
#include "cp_carkit.h"
#include "cp_mux.h"

#include <stdio.h>
#include <string.h>

void cp_mux_fake_io(struct cp_mux_io *io);   /* echo mode (no service set) */

int main(void)
{
    struct cp_mux_io io;
    struct cp_mux *m;
    struct cp_carkit *k;
    unsigned char buf[64];
    int n, fails = 0;
    const char *msg = "hello CarKit";

    cp_mux_fake_io(&io);
    printf("== CarKit service channel (fake iPhone, clear path)\n");
    m = cp_mux_open(&io, 500);
    if (!m) { printf("RESULT: FAIL (mux open)\n"); return 1; }

    k = cp_carkit_open(m, 49152, 0, NULL, 500);     /* the port StartService would return */
    if (!k) { printf("RESULT: FAIL (CarKit connect)\n"); cp_mux_free(m); return 1; }
    printf("  connected to the CarKit port\n");

    if (cp_carkit_send(k, (const uint8_t *)msg, strlen(msg)) != 0) { printf("  send FAILED\n"); fails++; }
    n = cp_carkit_recv(k, buf, sizeof buf - 1, 500);
    if (n > 0) { buf[n] = 0; printf("  channel round-trip: got \"%s\"\n", buf); }
    else { printf("  recv FAILED\n"); fails++; }
    if (n <= 0 || strcmp((char *)buf, msg)) fails++;

    cp_carkit_close(k);
    cp_mux_free(m);
    printf("RESULT: %s\n", fails ? "FAIL" :
           "PASS (CarKit channel opens and carries bytes; its TLS = cp_tls, and the car is next)");
    return fails ? 1 : 0;
}
