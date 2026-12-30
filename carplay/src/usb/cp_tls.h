/*
 * The TLS seam for the lockdown session. After StartSession reports EnableSessionSSL, every
 * further lockdown message travels inside a TLS session carried over the same usbmux
 * connection. Both ends authenticate with the pair record's root identity (RootCertificate +
 * RootPrivateKey); the peer is already pinned by pairing, so the session is a confidentiality
 * layer rather than a trust decision.
 *
 * This is only the interface. The real implementation (mbed TLS client over cp_mux_conn) is a
 * separate source file; the PC/stub build links a pass-through that proves the plumbing without
 * encrypting. cp_lockdown routes its bytes through here whenever a session is active.
 */
#ifndef CP_TLS_H
#define CP_TLS_H

#include <stddef.h>
#include <stdint.h>

/* Byte transport under TLS (the same shape as cp_mux_io, so lockdown plugs its mux connection in
 * and the PC test plugs in an in-memory pipe). write sends all len bytes (0 on success, -1 error);
 * read returns bytes (>0), 0 on timeout, <0 on error/close. The pointer is copied by cp_tls_start. */
struct cp_tls_io {
    int (*write)(void *ctx, const uint8_t *buf, size_t len);
    int (*read)(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms);
    void *ctx;
};

struct cp_tls;

/* Starts a TLS client session over io, authenticating with PEM cert+key. NULL on failure. */
struct cp_tls *cp_tls_start(const struct cp_tls_io *io, const unsigned char *cert, size_t cert_len,
                            const unsigned char *key, size_t key_len, int timeout_ms);

/* Sends len bytes inside the session. 0 on success, -1 on error. */
int cp_tls_send(struct cp_tls *t, const uint8_t *buf, size_t len);

/* Reads up to maxlen bytes. >0 bytes, 0 on timeout, <0 on error/close. */
int cp_tls_recv(struct cp_tls *t, uint8_t *buf, size_t maxlen, int timeout_ms);

void cp_tls_free(struct cp_tls *t);

#endif /* CP_TLS_H */
