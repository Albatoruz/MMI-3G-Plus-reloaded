/*
 * A pretend iPhone's iAP2, at the message level, for the authentication test. Over the in-memory
 * transport it completes link sync, then drives identification and authentication as the device:
 * StartIdentification, IdentificationAccepted, RequestAuthenticationCertificate, a 32-byte
 * challenge, and finally it VERIFIES our AuthenticationResponse signature with mbed TLS against
 * the public key of the supplied identity before sending AuthenticationSucceeded. So the test
 * exercises the real MFi signer end to end. Thread-free: pumped on write/read. Frames link packets
 * and messages exactly as our code does, so it proves self-consistency, not the byte layout vs Apple.
 */
#include "cp_iap2.h"
#include "cp_iap2_msg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mbedtls/ecdsa.h"
#include "mbedtls/ecp.h"
#include "mbedtls/pk.h"

enum { SOP0 = 0xFF, SOP1 = 0x5A };
enum { CTL_SYN = 0x80, CTL_ACK = 0x40 };
#define HDR 9
#define BUF (64 * 1024)

static struct {
    uint8_t h2p[BUF]; size_t h2p_len;
    uint8_t p2h[BUF]; size_t p2h_len, p2h_off;
    uint8_t seq, rxseq;
    int synced, started, greeted;
    uint8_t challenge[32];
    const char *certs_dir;
    int sig_ok;
    int got_start_session;           /* set when the accessory sends CarPlayStartSession */
} D;

int cp_iap2_device_got_start_session(void) { return D.got_start_session; }

void cp_iap2_device_set_certs(const char *dir) { D.certs_dir = dir; }

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint8_t cksum(const uint8_t *p, size_t n)
{ unsigned s = 0; size_t i; for (i = 0; i < n; i++) s += p[i]; return (uint8_t)((0x100 - (s & 0xFF)) & 0xFF); }

/* Queue a link packet from the device to the accessory. */
static void link_send(uint8_t control, uint8_t ack, uint8_t session, const uint8_t *pl, size_t pn)
{
    uint8_t *p = D.p2h + D.p2h_len;
    size_t total = HDR + (pn ? pn + 1 : 0);
    if (D.p2h_len + total > BUF) return;
    p[0] = SOP0; p[1] = SOP1; put16(p + 2, (uint16_t)total);
    p[4] = control; p[5] = D.seq; p[6] = ack; p[7] = session;
    p[8] = cksum(p, 8);
    if (pn) { memcpy(p + 9, pl, pn); p[9 + pn] = cksum(pl, pn); }
    D.p2h_len += total;
    if (control & CTL_ACK && pn) D.seq++;
}

/* Queue an iAP2 message as the payload of a control-session data packet. */
static void msg_send(uint16_t msgid, const struct iap2_param *params, size_t np)
{
    uint8_t msg[2048];
    size_t n = iap2_msg_build(msg, sizeof msg, msgid, params, np);
    if (n) link_send(CTL_ACK, D.rxseq, CP_IAP2_CONTROL_SESSION, msg, n);
}

static int rng(void *c, unsigned char *o, size_t l) { (void)c; while (l--) *o++ = (unsigned char)rand(); return 0; }

/* Verify a raw r||s signature over the 32-byte challenge, using the public key in identity.pk8. */
static int verify_signature(const uint8_t *sig)
{
    char path[1024];
    FILE *f;
    long len;
    unsigned char *key = NULL;
    mbedtls_pk_context pk;
    mbedtls_ecp_group grp;
    mbedtls_mpi d, r, s;
    mbedtls_ecp_point Q;
    int ok = 0;

    snprintf(path, sizeof path, "%s/identity.pk8", D.certs_dir ? D.certs_dir : "Certs");
    if (!(f = fopen(path, "rb"))) return 0;
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    if (len > 0 && (key = malloc((size_t)len)) && fread(key, 1, (size_t)len, f) == (size_t)len) {
        mbedtls_pk_init(&pk); mbedtls_ecp_group_init(&grp);
        mbedtls_mpi_init(&d); mbedtls_mpi_init(&r); mbedtls_mpi_init(&s); mbedtls_ecp_point_init(&Q);
        if (mbedtls_pk_parse_key(&pk, key, (size_t)len, NULL, 0, rng, NULL) == 0 &&
            mbedtls_ecp_export(mbedtls_pk_ec(pk), &grp, &d, &Q) == 0 &&
            mbedtls_mpi_read_binary(&r, sig, 32) == 0 &&
            mbedtls_mpi_read_binary(&s, sig + 32, 32) == 0 &&
            mbedtls_ecdsa_verify(&grp, D.challenge, 32, &Q, &r, &s) == 0)
            ok = 1;
        mbedtls_ecp_point_free(&Q); mbedtls_mpi_free(&s); mbedtls_mpi_free(&r);
        mbedtls_mpi_free(&d); mbedtls_ecp_group_free(&grp); mbedtls_pk_free(&pk);
    }
    if (f) fclose(f);
    free(key);
    return ok;
}

static void on_message(const uint8_t *msg, size_t len)
{
    uint16_t id = 0;
    if (iap2_msg_id(msg, len, &id) != 0) return;
    if (id == IAP2_IdentificationInformation) {
        /* literal numbers on purpose: independent of the header our own side uses */
        size_t sl = 0, rl = 0, ul = 0, i; int out = 0, in = 0, usb = 0;
        const uint8_t *s = iap2_msg_param(msg, len, 6, &sl), *r = iap2_msg_param(msg, len, 7, &rl), *u = iap2_msg_param(msg, len, 16, &ul);
        for (i = 0; s && i + 1 < sl; i += 2) if (get16(s + i) == 0x4301) out = 1;
        for (i = 0; r && i + 1 < rl; i += 2) if (get16(r + i) == 0x4300) in = 1;
        for (i = 0; u && i + 4 <= ul && get16(u + i) >= 4; i += get16(u + i)) if (get16(u + i + 2) == 3 && get16(u + i) == 5 && u[i + 4] == 3) usb = 1;
        if (!out || !in || !usb) { msg_send(IAP2_IdentificationRejected, NULL, 0); return; }
        msg_send(IAP2_IdentificationAccepted, NULL, 0);
        msg_send(IAP2_RequestAuthenticationCertificate, NULL, 0);
    } else if (id == IAP2_AuthenticationCertificate) {
        struct iap2_param p;
        size_t i;
        for (i = 0; i < 32; i++) D.challenge[i] = (uint8_t)(i * 7 + 1);  /* fixed, reproducible */
        p.id = IAP2_P_Blob; p.data = D.challenge; p.len = 32;
        msg_send(IAP2_RequestAuthenticationChallengeResponse, &p, 1);
    } else if (id == IAP2_AuthenticationResponse) {
        size_t slen = 0;
        const uint8_t *sig = iap2_msg_param(msg, len, IAP2_P_Blob, &slen);
        D.sig_ok = (sig && slen == 64 && verify_signature(sig));
        msg_send(D.sig_ok ? IAP2_AuthenticationSucceeded : IAP2_AuthenticationFailed, NULL, 0);
        if (D.sig_ok)
            msg_send(0x4300, NULL, 0);   /* CarPlay is available -> accessory starts it */
    } else if (id == 0x4301) {
        size_t gl = 0, pl = 0;
        const uint8_t *g = iap2_msg_param(msg, len, 0, &gl), *p = iap2_msg_param(msg, len, 2, &pl);
        D.got_start_session = g && gl > 5 && get16(g) == gl && get16(g + 2) == 0 && !memcmp(g + 4, "fe80::", 6) && g[gl - 1] == 0
                              && p && pl == 4 && p[0] == 0 && p[1] == 0 && get16(p + 2) == 7000;
    }
}

static void pump(void)
{
    size_t i = 0;
    while (D.h2p_len - i >= 4) {
        const uint8_t *p = D.h2p + i;
        size_t total, pl;
        uint8_t control;
        if (p[0] == 0xFF && p[1] == 0x55) {          /* the greeting: a real phone wants it and sends its own */
            static const uint8_t mk[6] = { 0xFF, 0x55, 0x02, 0x00, 0xEE, 0x10 };
            if (D.h2p_len - i < 6) break;
            if (!memcmp(p, mk, 6)) { D.greeted = 1; memcpy(D.p2h + D.p2h_len, mk, 6); D.p2h_len += 6; }
            i += 6; continue;
        }
        if (!D.greeted) { i = D.h2p_len; break; }
        if (p[0] != SOP0 || p[1] != SOP1) { i = D.h2p_len; break; }
        total = get16(p + 2);
        if (total < HDR || i + total > D.h2p_len) break;
        control = p[4];
        D.rxseq = p[5];
        pl = total > HDR ? total - HDR - 1 : 0;
        if (control & CTL_SYN) {
            uint8_t syn[16]; size_t n = 0;
            syn[n++] = 0x01; syn[n++] = 0x04; put16(syn + n, 2048); n += 2;
            put16(syn + n, 1000); n += 2; put16(syn + n, 100); n += 2; syn[n++] = 0x03; syn[n++] = 0x03;
            link_send(CTL_SYN | CTL_ACK, (uint8_t)(D.rxseq + 1), 0, syn, n);
            D.seq++;
            D.synced = 1;
        } else if (pl) {
            on_message(p + 9, pl);
        } else if (D.synced && !D.started) {     /* the handshake-completing ACK: start identifying */
            D.started = 1;
            msg_send(IAP2_StartIdentification, NULL, 0);
        }
        i += total;
    }
    if (i) { memmove(D.h2p, D.h2p + i, D.h2p_len - i); D.h2p_len -= i; }
}

static int dev_write(void *ctx, const uint8_t *buf, size_t len)
{
    (void)ctx;
    if (D.h2p_len + len > BUF) return -1;
    memcpy(D.h2p + D.h2p_len, buf, len);
    D.h2p_len += len;
    pump();
    return 0;
}

static int dev_read(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    size_t n;
    (void)ctx; (void)timeout_ms;
    if (D.p2h_off == D.p2h_len) { D.p2h_off = D.p2h_len = 0; pump(); }
    if (D.p2h_off == D.p2h_len) return 0;
    n = D.p2h_len - D.p2h_off;
    if (n > maxlen) n = maxlen;
    memcpy(buf, D.p2h + D.p2h_off, n);
    D.p2h_off += n;
    return (int)n;
}

void cp_iap2_device_io(struct cp_iap2_io *io)
{
    const char *dir = D.certs_dir;
    memset(&D, 0, sizeof D);
    D.certs_dir = dir;
    io->write = dev_write;
    io->read = dev_read;
    io->ctx = 0;
}
