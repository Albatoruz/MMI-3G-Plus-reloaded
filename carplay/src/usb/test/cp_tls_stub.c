/*
 * Pass-through stand-in for cp_tls, FOR TESTS ONLY. No handshake, no encryption: it just forwards
 * bytes through the given transport, so the lockdown StartSession/StartService plumbing can be
 * exercised on the PC without the real TLS layer. The real mbed TLS client (cp_tls.c) replaces it;
 * this file is never shipped and never reaches the MMI product. (Used by the message-flow tests;
 * the real cp_tls has its own loopback test.)
 */
#include "cp_tls.h"

#include <stdlib.h>

struct cp_tls { struct cp_tls_io io; };

struct cp_tls *cp_tls_start(const struct cp_tls_io *io, const unsigned char *cert, size_t cert_len,
                            const unsigned char *key, size_t key_len, int timeout_ms)
{
    struct cp_tls *t;
    (void)cert; (void)cert_len; (void)key; (void)key_len; (void)timeout_ms;
    if (!io || !io->write || !io->read) return NULL;
    t = malloc(sizeof *t);
    if (t) t->io = *io;
    return t;
}

int cp_tls_send(struct cp_tls *t, const uint8_t *buf, size_t len)
{
    return t ? t->io.write(t->io.ctx, buf, len) : -1;
}

int cp_tls_recv(struct cp_tls *t, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    return t ? t->io.read(t->io.ctx, buf, maxlen, timeout_ms) : -1;
}

void cp_tls_free(struct cp_tls *t) { free(t); }
