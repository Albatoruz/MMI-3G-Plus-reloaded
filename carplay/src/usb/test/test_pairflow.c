/*
 * Offline test for the lockdown pairing choreography: a fake iPhone runs a stateful lockdown
 * service and the real client runs the whole sequence — QueryType, Pair ("Trust this computer",
 * with the phone showing its prompt once before accepting), StartSession (asks for SSL, so the
 * TLS seam is engaged — here the pass-through stub), and StartService (returns a port). No real
 * iPhone and no car; the TLS is a stub, so this proves the message flow and the plumbing, not the
 * cryptographic handshake (that is the real cp_tls, built next). Exits 0 only on success.
 */
#include "cp_lockdown.h"
#include "cp_mux.h"
#include "cp_plist.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/pk.h"
#include "mbedtls/rsa.h"

void cp_mux_fake_io(struct cp_mux_io *io);
void cp_mux_fake_set_service(int (*fn)(const uint8_t *, size_t, uint8_t *, size_t *));

static uint32_t get32be(const uint8_t *p)
{ return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void put32be(uint8_t *p, uint32_t v)
{ p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

static unsigned char g_devpub[2048];   /* the fake phone's public key (PEM) */
static size_t g_devpub_len;
static int g_pair_calls;                /* phone shows its prompt on the first Pair */

static int seed_src(void *ctx, unsigned char *out, size_t len)
{
    static unsigned long c;
    unsigned long x = (unsigned long)time(NULL) ^ (c += 0x9e3779b9UL) ^ (unsigned long)(size_t)out;
    size_t i; (void)ctx;
    for (i = 0; i < len; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; out[i] = (unsigned char)x; }
    return 0;
}

/* Stateful fake lockdown: one [len][xml] in, one reply out. */
static int lockdown_service(const uint8_t *in, size_t inlen, uint8_t *out, size_t *outlen)
{
    uint32_t len;
    struct pl *req, *reply;
    const char *r;
    char *xml;
    size_t xl = 0;
    *outlen = 0;
    if (inlen < 4) return 0;
    len = get32be(in);
    if (len > inlen - 4) len = (uint32_t)(inlen - 4);
    req = pl_from_xml((const char *)in + 4, len);
    if (!req) return 0;
    r = pl_get_string(req, "Request");
    reply = pl_dict();
    if (r) pl_set(reply, "Request", pl_string(r));

    if (r && !strcmp(r, "QueryType")) {
        pl_set(reply, "Type", pl_string("com.apple.mobile.lockdown"));
    } else if (r && !strcmp(r, "GetValue")) {
        const char *key = pl_get_string(req, "Key");
        if (key) pl_set(reply, "Key", pl_string(key));
        if (key && !strcmp(key, "DevicePublicKey"))
            pl_set(reply, "Value", pl_data(g_devpub, g_devpub_len));
        else
            pl_set(reply, "Value", pl_string("18.2"));
    } else if (r && !strcmp(r, "Pair")) {
        if (++g_pair_calls < 2) {
            pl_set(reply, "Error", pl_string("PairingDialogResponsePending"));
        } else {
            unsigned char bag[16];
            size_t i; for (i = 0; i < sizeof bag; i++) bag[i] = (unsigned char)(i * 7 + 1);
            pl_set(reply, "EscrowBag", pl_data(bag, sizeof bag));
        }
    } else if (r && !strcmp(r, "StartSession")) {
        pl_set(reply, "SessionID", pl_string("SESS-TEST-1"));
        pl_set(reply, "EnableSessionSSL", pl_bool(1));
    } else if (r && !strcmp(r, "StartService")) {
        pl_set(reply, "Port", pl_int(49152));
        pl_set(reply, "EnableServiceSSL", pl_bool(0));
    } else {
        pl_set(reply, "Error", pl_string("UnknownRequest"));
    }

    xml = pl_to_xml(reply, &xl);
    if (xml && 4 + xl <= 64 * 1024) { put32be(out, (uint32_t)xl); memcpy(out + 4, xml, xl); *outlen = 4 + xl; }
    free(xml);
    pl_free(reply);
    pl_free(req);
    return 0;
}

int main(void)
{
    struct cp_mux_io io;
    struct cp_mux *m;
    struct lockdown *ld;
    struct pl *record = NULL;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_pk_context dk;
    const char *e;
    uint16_t port = 0;
    int ssl = -1, fails = 0;

    /* make the fake phone's key */
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_pk_init(&dk);
    mbedtls_ctr_drbg_seed(&drbg, seed_src, NULL, (const unsigned char *)"dev", 3);
    if (mbedtls_pk_setup(&dk, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA)) ||
        mbedtls_rsa_gen_key(mbedtls_pk_rsa(dk), mbedtls_ctr_drbg_random, &drbg, 2048, 65537) ||
        mbedtls_pk_write_pubkey_pem(&dk, g_devpub, sizeof g_devpub)) {
        printf("RESULT: FAIL (stand-in device key)\n"); return 1;
    }
    g_devpub_len = strlen((char *)g_devpub);

    cp_mux_fake_io(&io);
    cp_mux_fake_set_service(lockdown_service);
    printf("== lockdown pairing flow (fake iPhone, stub TLS)\n");

    m = cp_mux_open(&io, 500);
    ld = m ? lockdown_open(m, "MMI CarPlay", 500) : NULL;
    if (!ld) { printf("RESULT: FAIL (connect/QueryType)\n"); return 1; }
    printf("  connected, QueryType ok\n");

    e = lockdown_pair(ld, "MMI-BUID-TEST", &record, 8000);
    if (e) { printf("  Pair FAILED: %s\n", e); fails++; }
    else {
        size_t bl = 0;
        int has_bag = record && pl_get_data(record, "EscrowBag", &bl) != NULL;
        printf("  Pair ok after %d prompt(s); pair record kept%s\n", g_pair_calls - 1,
               has_bag ? " (with EscrowBag)" : "");
    }

    if (!fails) {
        e = lockdown_start_session(ld, record, 1000);
        if (e) { printf("  StartSession FAILED: %s\n", e); fails++; }
        else printf("  StartSession ok, TLS session engaged\n");
    }

    if (!fails) {
        if (lockdown_start_service(ld, "com.apple.mobile.insecure_notification_proxy", &port, &ssl, 1000) == 0)
            printf("  StartService ok: port %u, serviceSSL %d (sent through the session)\n", port, ssl);
        else { printf("  StartService FAILED\n"); fails++; }
    }

    pl_free(record);
    lockdown_close(ld);
    cp_mux_free(m);
    mbedtls_pk_free(&dk);
    mbedtls_ctr_drbg_free(&drbg);
    printf("RESULT: %s\n", fails ? "FAIL" :
           "PASS (Pair/StartSession/StartService flow works; real TLS + a live iPhone still to come)");
    return fails ? 1 : 0;
}
