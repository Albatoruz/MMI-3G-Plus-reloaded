/* Offline test for the lockdown client: a fake lockdown service runs on the fake iPhone's mux,
 * answering QueryType and GetValue. The real client connects, checks QueryType and reads a
 * value. Exercises cp_mux + cp_plist + cp_lockdown together. Exits 0 only on success. */
#include "cp_lockdown.h"
#include "cp_mux.h"
#include "cp_plist.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void cp_mux_fake_io(struct cp_mux_io *io);
void cp_mux_fake_set_service(int (*fn)(const uint8_t *, size_t, uint8_t *, size_t *));

static uint32_t get32be(const uint8_t *p)
{ return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void put32be(uint8_t *p, uint32_t v)
{ p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

/* Minimal lockdown server: one [len][xml] message in, one reply out. */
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
    if (r && !strcmp(r, "QueryType")) {
        pl_set(reply, "Request", pl_string("QueryType"));
        pl_set(reply, "Type", pl_string("com.apple.mobile.lockdown"));
    } else if (r && !strcmp(r, "GetValue")) {
        const char *key = pl_get_string(req, "Key");
        pl_set(reply, "Request", pl_string("GetValue"));
        if (key) pl_set(reply, "Key", pl_string(key));
        pl_set(reply, "Value", pl_string(key && !strcmp(key, "ProductVersion") ? "18.2" : "?"));
    } else {
        pl_set(reply, "Request", pl_string(r ? r : ""));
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
    char *ver;
    int fails = 0;

    cp_mux_fake_io(&io);
    cp_mux_fake_set_service(lockdown_service);
    printf("== lockdown over usbmux (fake iPhone)\n");

    m = cp_mux_open(&io, 500);
    if (!m) { printf("RESULT: FAIL (mux open)\n"); return 1; }

    ld = lockdown_open(m, "CarPlay Test", 500);
    if (!ld) { printf("RESULT: FAIL (QueryType / connect)\n"); cp_mux_free(m); return 1; }
    printf("  connected, QueryType = com.apple.mobile.lockdown\n");

    ver = lockdown_get_value(ld, "ProductVersion", 500);
    if (ver && !strcmp(ver, "18.2")) printf("  GetValue ProductVersion = %s: ok\n", ver);
    else { printf("  GetValue FAILED (%s)\n", ver ? ver : "null"); fails++; }
    free(ver);

    lockdown_close(ld);
    cp_mux_free(m);
    printf("RESULT: %s\n", fails ? "FAIL" :
           "PASS (lockdown plist exchange works; Trust pairing + TLS still to build, and the car)");
    return fails ? 1 : 0;
}
