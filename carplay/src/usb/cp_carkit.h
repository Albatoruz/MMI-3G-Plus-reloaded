/*
 * The CarKit service channel. After lockdown's StartService("com.apple.carkit.service") returns a
 * port (and whether it wants SSL), this opens a usbmux connection to that port and, if asked, runs
 * a second TLS session over it (the same pair-record root identity, peer pinned by pairing). The
 * iAP2 link then runs inside this channel; that is the next layer.
 *
 * Reuses cp_mux (the multiplexer) and cp_tls (the TLS client). Our own code. Because the current
 * cp_mux carries one connection at a time, the caller closes the lockdown connection before opening
 * this one (the port is already known by then).
 */
#ifndef CP_CARKIT_H
#define CP_CARKIT_H

#include <stddef.h>
#include <stdint.h>
#include "cp_mux.h"
#include "cp_plist.h"

struct cp_carkit;

/* Connects to the CarKit service port; if service_ssl, upgrades to TLS using the record's
 * RootCertificate/RootPrivateKey. NULL on failure. record may be NULL only when service_ssl == 0. */
struct cp_carkit *cp_carkit_open(struct cp_mux *mux, uint16_t port, int service_ssl,
                                 const struct pl *record, int timeout_ms);

int cp_carkit_send(struct cp_carkit *k, const uint8_t *buf, size_t len);              /* 0 ok */
int cp_carkit_recv(struct cp_carkit *k, uint8_t *buf, size_t maxlen, int timeout_ms); /* >0/0/<0 */

void cp_carkit_close(struct cp_carkit *k);

#endif /* CP_CARKIT_H */
