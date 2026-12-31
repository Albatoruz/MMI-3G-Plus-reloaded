/* Offline round-trip test for cp_mux against the fake iPhone: version handshake, open a TCP
 * connection to the lockdown port, send bytes, receive the echo. Exits 0 only on success. */
#include "cp_mux.h"

#include <stdio.h>
#include <string.h>

void cp_mux_fake_io(struct cp_mux_io *io);

/* like the stuck messages in the car: some contents never get through, so the same thing must go in another shape */
static struct cp_mux_io real; static int refused, late; extern int fake_holes;
static int picky(void *c, const uint8_t *b, size_t n)
{ unsigned s = 0; size_t i; for (i = 0; i < n; i++) s = s * 31 + b[i]; if (n > 64 && s % 11 == 0) { refused++; return refused > 5000 ? -1 : 1; }
  if (n > 64 && s % 41 == 0) { late++; real.write(c, b, n); return 1; }              /* it arrived, but we are told it did not */
  return real.write(c, b, n); }

int main(void)
{
    struct cp_mux_io io;
    struct cp_mux *m;
    struct cp_mux_conn *c;
    const char *msg = "lockdown hello";
    uint8_t buf[128];
    int n, fails = 0;

    cp_mux_fake_io(&io); real = io; io.write = picky;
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

    {   /* long and different messages: every byte back, in order, though some shapes were refused */
        static uint8_t a[1500], b[1500]; int k, i, got;
        for (k = 0; k < 40 && !fails; k++) {
            int len = 100 + k * 35; for (i = 0; i < len; i++) a[i] = (uint8_t)(i * 7 + k * 13 + (i >> 8));
            if (cp_mux_send(c, a, (size_t)len) != len) fails++;
            for (got = 0; got < len && (n = cp_mux_recv(c, b + got, sizeof b - (size_t)got, 8000)) > 0; got += n) ;
            if (got != len || memcmp(a, b, (size_t)len)) fails++;
        }
        printf("  40 long messages with %d refused shapes, %d arrived unnoticed, %d out of order: %s\n", refused, late, fake_holes, fails ? "FAILED" : "ok"); if (refused < 20 || late < 2) fails++;
    }

    cp_mux_close(c);
    cp_mux_free(m);
    printf("RESULT: %s\n", fails ? "FAIL" : "PASS (usbmux framing + mini-TCP work; the real phone still needs the car)");
    return fails ? 1 : 0;
}
