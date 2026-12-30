/* CarKit service channel. See cp_carkit.h. Our own code. */
#include "cp_carkit.h"
#include "cp_tls.h"
#include "../cp_note.h"

#include <stdlib.h>

struct cp_carkit {
    struct cp_mux_conn *c;
    struct cp_tls *tls;          /* non-NULL when the service runs over TLS */
};

/* cp_tls_io over the mux connection. */
static int ck_write(void *ctx, const uint8_t *b, size_t n)
{ return cp_mux_send((struct cp_mux_conn *)ctx, b, n) == (int)n ? 0 : -1; }
static int ck_read(void *ctx, uint8_t *b, size_t max, int t)
{ return cp_mux_recv((struct cp_mux_conn *)ctx, b, max, t); }

struct cp_carkit *cp_carkit_open(struct cp_mux *mux, uint16_t port, int service_ssl,
                                 const struct pl *record, int timeout_ms)
{
    struct cp_carkit *k = calloc(1, sizeof *k);
    if (!k) return NULL;
    k->c = cp_mux_connect(mux, port, timeout_ms);
    if (!k->c) { cp_note("CarKit: no connection to port %u", port); free(k); return NULL; }
    if (service_ssl) {
        size_t cl = 0, kl = 0;
        const unsigned char *cert = record ? pl_get_data(record, "RootCertificate", &cl) : NULL;
        const unsigned char *key = record ? pl_get_data(record, "RootPrivateKey", &kl) : NULL;
        struct cp_tls_io io;
        if (!cert || !key) { cp_carkit_close(k); return NULL; }
        io.write = ck_write; io.read = ck_read; io.ctx = k->c;
        k->tls = cp_tls_start(&io, cert, cl, key, kl, timeout_ms);
        if (!k->tls) { cp_carkit_close(k); return NULL; }
    }
    return k;
}

int cp_carkit_send(struct cp_carkit *k, const uint8_t *buf, size_t len)
{
    if (!k) return -1;
    if (k->tls) return cp_tls_send(k->tls, buf, len);
    return cp_mux_send(k->c, buf, len) == (int)len ? 0 : -1;
}

int cp_carkit_recv(struct cp_carkit *k, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    if (!k) return -1;
    if (k->tls) return cp_tls_recv(k->tls, buf, maxlen, timeout_ms);
    return cp_mux_recv(k->c, buf, maxlen, timeout_ms);
}

void cp_carkit_close(struct cp_carkit *k)
{
    if (!k) return;
    if (k->tls) cp_tls_free(k->tls);
    if (k->c) cp_mux_close(k->c);
    free(k);
}
