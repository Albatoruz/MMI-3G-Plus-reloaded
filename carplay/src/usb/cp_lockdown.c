/* lockdown client over usbmux. See cp_lockdown.h. Our own code. */
#include "cp_lockdown.h"
#include "../cp_note.h"
#include "cp_pair.h"
#include "cp_tls.h"

#include <stdio.h>

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
static void cp_sleep(int ms) { Sleep(ms); }
#else
#include <time.h>
static void cp_sleep(int ms) { struct timespec ts; ts.tv_sec = ms / 1000; ts.tv_nsec = (long)(ms % 1000) * 1000000L; nanosleep(&ts, NULL); }
#endif

#define LOCKDOWN_TYPE "com.apple.mobile.lockdown"
#define PROTOCOL_VERSION "2"
#define MAX_MSG (1024 * 1024)
#define PAIR_POLL_MS 700

struct lockdown {
    struct cp_mux_conn *c;
    struct cp_tls *tls;          /* non-NULL once StartSession turns on SSL */
    char label[64];
    char session_id[64];
};

/* One send/one receive, routed through TLS once a session is active. */
static int tx(struct lockdown *ld, const uint8_t *buf, size_t n)
{
    if (ld->tls) return cp_tls_send(ld->tls, buf, n);
    return cp_mux_send(ld->c, buf, n) == (int)n ? 0 : -1;
}
static int rx(struct lockdown *ld, uint8_t *buf, size_t max, int timeout_ms)
{
    if (ld->tls) return cp_tls_recv(ld->tls, buf, max, timeout_ms);
    return cp_mux_recv(ld->c, buf, max, timeout_ms);
}

/* cp_tls_io adapters: carry TLS over the raw mux connection (ctx is the struct cp_mux_conn *). */
static int tls_write(void *ctx, const uint8_t *buf, size_t len)
{ return cp_mux_send((struct cp_mux_conn *)ctx, buf, len) == (int)len ? 0 : -1; }
static int tls_read(void *ctx, uint8_t *buf, size_t max, int timeout_ms)
{ return cp_mux_recv((struct cp_mux_conn *)ctx, buf, max, timeout_ms); }

static void put32be(uint8_t *p, uint32_t v)
{ p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static uint32_t get32be(const uint8_t *p)
{ return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* Reads exactly n bytes. 0 on success, -1 on timeout/close. */
static int recv_n(struct lockdown *ld, uint8_t *buf, size_t n, int timeout_ms)
{
    size_t got = 0;
    while (got < n) {
        int r = rx(ld, buf + got, n - got, timeout_ms);
        if (r <= 0) return -1;
        got += (size_t)r;
    }
    return 0;
}

static int send_plist(struct lockdown *ld, const struct pl *msg)
{
    size_t len = 0;
    char *xml = pl_to_xml(msg, &len);
    uint8_t *pkt;
    int rc;
    if (!xml) return -1;
    pkt = malloc(4 + len);
    if (!pkt) { free(xml); return -1; }
    put32be(pkt, (uint32_t)len);
    memcpy(pkt + 4, xml, len);
    rc = tx(ld, pkt, 4 + len);
    free(pkt);
    free(xml);
    return rc;
}

static struct pl *recv_plist(struct lockdown *ld, int timeout_ms)
{
    uint8_t hdr[4];
    uint32_t len;
    uint8_t *body;
    struct pl *reply;
    if (recv_n(ld, hdr, 4, timeout_ms)) return NULL;
    len = get32be(hdr);
    if (len == 0 || len > MAX_MSG) return NULL;
    body = malloc(len + 1);
    if (!body) return NULL;
    if (recv_n(ld, body, len, timeout_ms)) { free(body); return NULL; }
    body[len] = 0;
    reply = pl_from_xml((char *)body, len);
    free(body);
    return reply;
}

struct pl *lockdown_call(struct lockdown *ld, struct pl *request, int timeout_ms)
{
    if (!ld || !request) return NULL;
    if (pl_set(request, "Label", pl_string(ld->label)) != 0) return NULL;
    if (send_plist(ld, request) != 0) return NULL;
    return recv_plist(ld, timeout_ms);
}

static struct pl *make_request(const char *name)
{
    struct pl *d = pl_dict();
    if (d && pl_set(d, "Request", pl_string(name)) != 0) { pl_free(d); return NULL; }
    return d;
}

struct lockdown *lockdown_open(struct cp_mux *mux, const char *label, int timeout_ms)
{
    struct lockdown *ld = calloc(1, sizeof *ld);
    struct pl *req, *reply;
    const char *type;
    int ok;
    if (!ld) return NULL;
    snprintf(ld->label, sizeof ld->label, "%s", label ? label : "CarPlay");
    ld->c = cp_mux_connect(mux, CP_MUX_LOCKDOWN_PORT, timeout_ms);
    if (!ld->c) { free(ld); return NULL; }

    req = make_request("QueryType");
    reply = req ? lockdown_call(ld, req, timeout_ms) : NULL;
    type = pl_get_string(reply, "Type");
    ok = type && strcmp(type, LOCKDOWN_TYPE) == 0;
    pl_free(req);
    pl_free(reply);
    if (!ok) { lockdown_close(ld); return NULL; }
    return ld;
}

char *lockdown_get_value(struct lockdown *ld, const char *key, int timeout_ms)
{
    struct pl *req = make_request("GetValue"), *reply;
    const char *val;
    char *out = NULL;
    if (!req) return NULL;
    if (key) pl_set(req, "Key", pl_string(key));
    reply = lockdown_call(ld, req, timeout_ms);
    val = pl_get_string(reply, "Value");
    if (val) out = strdup(val);
    pl_free(req);
    pl_free(reply);
    return out;
}

/* GetValue that returns a <data> value (e.g. DevicePublicKey). malloc'd copy + *len, or NULL. */
static unsigned char *get_data_value(struct lockdown *ld, const char *key, size_t *len, int timeout_ms)
{
    struct pl *req = make_request("GetValue"), *reply;
    const unsigned char *d;
    size_t dl = 0;
    unsigned char *out = NULL;
    if (!req) return NULL;
    if (key) pl_set(req, "Key", pl_string(key));
    reply = lockdown_call(ld, req, timeout_ms);
    d = pl_get_data(reply, "Value", &dl);
    if (d && dl && (out = malloc(dl)) != NULL) { memcpy(out, d, dl); *len = dl; }
    pl_free(req);
    pl_free(reply);
    return out;
}

/* Builds the Pair request's PairRecord subset (the three certs + HostID + SystemBUID). */
static struct pl *pair_subset(const struct pl *record)
{
    static const char *const certs[] = {"DeviceCertificate", "HostCertificate", "RootCertificate"};
    struct pl *sub = pl_dict();
    unsigned i;
    if (!sub) return NULL;
    for (i = 0; i < 3; i++) {
        size_t l = 0;
        const unsigned char *c = pl_get_data(record, certs[i], &l);
        if (c) pl_set(sub, certs[i], pl_data(c, l));
    }
    pl_set(sub, "HostID", pl_string(pl_get_string(record, "HostID")));
    pl_set(sub, "SystemBUID", pl_string(pl_get_string(record, "SystemBUID")));
    return sub;
}

const char *lockdown_pair(struct lockdown *ld, const char *system_buid, struct pl **record_out, int total_ms)
{
    static char err[64];
    unsigned char *devpub;
    size_t devlen = 0;
    struct pl *record = NULL;
    int elapsed = 0;
    if (record_out) *record_out = NULL;
    if (!ld) return "ConnectionFailed";

    devpub = get_data_value(ld, "DevicePublicKey", &devlen, 10000);
    if (!devpub) return "NoDevicePublicKey";
    cp_note("Trust: our keys (made since the start, this can take a while)");
    if (cp_pair_generate(&record, devpub, devlen, system_buid ? system_buid : "") != 0 || !record) {
        free(devpub);
        return "PairRecordFailed";
    }
    free(devpub);
    cp_note("Trust: keys ready, asking the iPhone");

    for (;;) {
        struct pl *req = make_request("Pair");
        struct pl *sub = pair_subset(record);
        struct pl *opts = pl_dict();
        struct pl *reply;
        const char *e;
        if (!req || !sub || !opts) { pl_free(req); pl_free(sub); pl_free(opts); pl_free(record); return "ConnectionFailed"; }
        pl_set(opts, "ExtendedPairingErrors", pl_bool(1));
        pl_set(req, "PairRecord", sub);
        pl_set(req, "ProtocolVersion", pl_string(PROTOCOL_VERSION));
        pl_set(req, "PairingOptions", opts);
        reply = lockdown_call(ld, req, total_ms > 0 ? total_ms : 30000);
        pl_free(req);
        if (!reply) { pl_free(record); return "ConnectionFailed"; }

        e = pl_get_string(reply, "Error");
        if (!e) {                              /* paired: keep any EscrowBag */
            size_t bl = 0;
            const unsigned char *bag = pl_get_data(reply, "EscrowBag", &bl);
            if (bag) pl_set(record, "EscrowBag", pl_data(bag, bl));
            pl_free(reply);
            if (record_out) *record_out = record; else pl_free(record);
            return NULL;
        }
        snprintf(err, sizeof err, "%s", e);
        pl_free(reply);
        if (strcmp(err, "PairingDialogResponsePending") || !elapsed) cp_note("Trust: the iPhone says %s", err);
        /* The phone is still showing its prompt: wait and ask again, until we run out of time. */
        if (!strcmp(err, "PairingDialogResponsePending") && elapsed < total_ms) {
            cp_sleep(PAIR_POLL_MS);
            elapsed += PAIR_POLL_MS;
            continue;
        }
        pl_free(record);
        return err;                            /* UserDeniedPairing, timeout, etc. */
    }
}

const char *lockdown_start_session(struct lockdown *ld, const struct pl *record, int timeout_ms)
{
    static char err[64];
    struct pl *req = make_request("StartSession"), *reply;
    const char *sid, *e;
    if (!req) return "ConnectionFailed";
    pl_set(req, "HostID", pl_string(pl_get_string(record, "HostID")));
    pl_set(req, "SystemBUID", pl_string(pl_get_string(record, "SystemBUID")));
    reply = lockdown_call(ld, req, timeout_ms);
    pl_free(req);
    if (!reply) return "ConnectionFailed";
    e = pl_get_string(reply, "Error");
    if (e) { snprintf(err, sizeof err, "%s", e); pl_free(reply); return err; }
    sid = pl_get_string(reply, "SessionID");
    snprintf(ld->session_id, sizeof ld->session_id, "%s", sid ? sid : "");
    if (pl_get_bool(reply, "EnableSessionSSL")) {
        size_t cl = 0, kl = 0;
        const unsigned char *cert = pl_get_data(record, "RootCertificate", &cl);
        const unsigned char *key = pl_get_data(record, "RootPrivateKey", &kl);
        struct cp_tls_io tio;
        pl_free(reply);
        if (!cert || !key) return "SessionNoCerts";
        tio.write = tls_write; tio.read = tls_read; tio.ctx = ld->c;
        ld->tls = cp_tls_start(&tio, cert, cl, key, kl, timeout_ms);
        return ld->tls ? NULL : "SessionTLSFailed";
    }
    pl_free(reply);
    return NULL;
}

int lockdown_start_service(struct lockdown *ld, const char *service, uint16_t *port, int *ssl, int timeout_ms)
{
    struct pl *req = make_request("StartService"), *reply;
    long long p = 0;
    if (!req) return -1;
    pl_set(req, "Service", pl_string(service));
    reply = lockdown_call(ld, req, timeout_ms);
    pl_free(req);
    if (!reply) return -1;
    if (pl_get_string(reply, "Error")) cp_note("the iPhone refused the service: %s", pl_get_string(reply, "Error"));
    if (pl_get_string(reply, "Error") || pl_get_int(reply, "Port", &p) != 0 || p <= 0 || p > 65535) {
        pl_free(reply);
        return -1;
    }
    if (port) *port = (uint16_t)p;
    if (ssl) *ssl = pl_get_bool(reply, "EnableServiceSSL");
    pl_free(reply);
    return 0;
}

void lockdown_close(struct lockdown *ld)
{
    if (!ld) return;
    cp_tls_free(ld->tls);
    cp_mux_close(ld->c);
    free(ld);
}
