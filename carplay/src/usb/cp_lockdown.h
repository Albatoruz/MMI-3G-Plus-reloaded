/*
 * lockdown: the iPhone's service broker, reached over usbmux port 62078. We connect, confirm
 * QueryType, read values (GetValue), and later pair ("Trust this computer") and start the
 * services CarPlay needs. Messages are a 4-byte big-endian length followed by an XML plist.
 *
 * This file covers connect + QueryType + GetValue, then the pairing sequence: Pair ("Trust this
 * computer"), StartSession (which turns on a TLS session over the same connection) and
 * StartService. Pairing builds an RSA/certificate identity via cp_pair (mbed TLS); the TLS
 * upgrade goes through the cp_tls seam.
 */
#ifndef CP_LOCKDOWN_H
#define CP_LOCKDOWN_H

#include <stdint.h>
#include "cp_mux.h"
#include "cp_plist.h"

struct lockdown;

/* Opens a lockdown connection over the mux and checks QueryType. NULL on failure.
 * label names us in the phone's "Trust" list. */
struct lockdown *lockdown_open(struct cp_mux *mux, const char *label, int timeout_ms);

/* Sends a request dict (adds "Label"; does not free it) and returns the reply (caller frees
 * with pl_free), or NULL. */
struct pl *lockdown_call(struct lockdown *ld, struct pl *request, int timeout_ms);

/* GetValue for a key (NULL = the whole dict). Returns a malloc'd string, or NULL. */
char *lockdown_get_value(struct lockdown *ld, const char *key, int timeout_ms);

/* "Trust this computer": fetches the phone's public key, builds a fresh pair record, sends Pair,
 * and keeps asking while the phone shows its prompt, up to total_ms. On success returns NULL and,
 * if record_out is non-NULL, the pair record (caller frees with pl_free). Otherwise returns a
 * short error word the phone gave (e.g. "UserDeniedPairing"), or "Timeout"/"ConnectionFailed".
 * system_buid is a stable per-head-unit UUID string. */
const char *lockdown_pair(struct lockdown *ld, const char *system_buid, struct pl **record_out, int total_ms);

/* StartSession with the record's HostID/SystemBUID. If the phone asks for SSL, upgrades this
 * lockdown connection to a TLS session (record's RootCertificate/RootPrivateKey). From here on
 * every lockdown message travels inside that session. Returns NULL or a short error word. */
const char *lockdown_start_session(struct lockdown *ld, const struct pl *record, int timeout_ms);

/* StartService: asks the phone to start a named service and tells us its port (and whether that
 * service itself wants TLS). 0 on success. */
int lockdown_start_service(struct lockdown *ld, const char *service, uint16_t *port, int *ssl, int timeout_ms);

void lockdown_close(struct lockdown *ld);

#endif /* CP_LOCKDOWN_H */
