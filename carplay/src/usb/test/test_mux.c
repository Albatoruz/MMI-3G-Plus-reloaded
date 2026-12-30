/* Offline round-trip test for cp_mux against the fake iPhone: version handshake, open a TCP
 * connection to the lockdown port, send bytes, receive the echo. Exits 0 only on success. */
#include "cp_mux.h"

#include <stdio.h>
#include <string.h>

void cp_mux_fake_io(struct cp_mux_io *io);

int main(void)
{
    struct cp_mux_io io;
    struct cp_mux *m;
    struct cp_mux_conn *c;
    const char *msg = "lockdown hello";
    uint8_t buf[128];
    int n, fails = 0;

    cp_mux_fake_io(&io);
    printf("== usbmux round trip (fake iPhone)\n");

    m = cp_mux_open(&io, 500);
    if (!m) { printf("RESULT: FAIL (version handshake)\n"); return 1; }
    printf("  version negotiated: %d\n", cp_mux_version(m));
    if (cp_mux_version(m) != 2) fails++;

    c = cp_mux_connect(m, CP_MUX_LOCKDOWN_PORT, 500);
    if (!c) { printf("RESULT: FAIL (could not connect to port %d)\n", CP_MUX_LOCKDOWN_PORT); cp_mux_free(m); return 1; }
    printf("  connected to lockdown port %d\n", CP_MUX_LOCKDOWN_PORT);

    if (cp_mux_send(c, (const uint8_t *)msg, strlen(msg)) != (int)strlen(msg)) { printf("  send FAILED\n"); fails++; }
    n = cp_mux_recv(c, buf, sizeof buf, 500);
    if (n == (int)strlen(msg) && memcmp(buf, msg, n) == 0)
        printf("  sent %d bytes, got the same %d back: ok\n", (int)strlen(msg), n);
    else { printf("  echo FAILED (got %d bytes)\n", n); fails++; }

    cp_mux_close(c);
    cp_mux_free(m);
    printf("RESULT: %s\n", fails ? "FAIL" : "PASS (usbmux framing + mini-TCP work; the real phone still needs the car)");
    return fails ? 1 : 0;
}
