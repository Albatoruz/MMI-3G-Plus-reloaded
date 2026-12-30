/* iAP2 identification + authentication. See cp_iap2_auth.h. Our own code. */
#include "cp_iap2_auth.h"
#include "cp_iap2_msg.h"
#include "../cp_note.h"

#include <string.h>

#define MSGBUF 4096

static size_t be16_list(uint8_t *o, const uint16_t *v, size_t n)
{ size_t i; for (i = 0; i < n; i++) { o[2 * i] = (uint8_t)(v[i] >> 8); o[2 * i + 1] = (uint8_t)v[i]; } return 2 * n; }

static size_t sub_param(uint8_t *o, uint16_t id, const void *d, size_t n)
{
    o[0] = (uint8_t)((n + 4) >> 8); o[1] = (uint8_t)(n + 4); o[2] = (uint8_t)(id >> 8); o[3] = (uint8_t)id;
    if (n) memcpy(o + 4, d, n);
    return n + 4;
}

/* IdentificationInformation: who we are, every message we send or take, and the USB transport with the
 * iPhone's CarPlay interface. Only messages this program really handles are listed. */
static int send_identification(struct cp_iap2 *link, int usb_iface)
{
    static const uint16_t sent[] = { IAP2_AuthenticationCertificate, IAP2_AuthenticationResponse, IAP2_CarPlayStartSession };
    static const uint16_t taken[] = { IAP2_RequestAuthenticationCertificate, IAP2_RequestAuthenticationChallengeResponse,
                                      IAP2_AuthenticationFailed, IAP2_AuthenticationSucceeded, IAP2_CarPlayAvailability };
    static const char *text[] = { "Audi MMI CarPlay", "MMI3G+", "clean-room", "MMI-0001", "0.1", "1.0" };  /* parameters 0..5 */
    static const uint8_t power = 0, current[2] = { 0, 0 }, component[2] = { 0, 0 };
    static const char lang[] = "en", tname[] = "USBHostTransport";
    struct iap2_param p[13];
    uint8_t msg[512], s[16], r[16], usb[64], ifc = (uint8_t)usb_iface;
    size_t n, k, u = 0;
    for (k = 0; k < 6; k++) { p[k].id = (uint16_t)k; p[k].data = (const uint8_t *)text[k]; p[k].len = strlen(text[k]) + 1; }
    p[k].id = 6;  p[k].data = s; p[k++].len = be16_list(s, sent, sizeof sent / sizeof sent[0]);
    p[k].id = 7;  p[k].data = r; p[k++].len = be16_list(r, taken, sizeof taken / sizeof taken[0]);
    p[k].id = 8;  p[k].data = &power; p[k++].len = 1;
    p[k].id = 9;  p[k].data = current; p[k++].len = 2;
    p[k].id = 12; p[k].data = (const uint8_t *)lang; p[k++].len = sizeof lang;
    p[k].id = 13; p[k].data = (const uint8_t *)lang; p[k++].len = sizeof lang;
    u += sub_param(usb + u, 0, component, 2);
    u += sub_param(usb + u, 1, tname, sizeof tname);
    u += sub_param(usb + u, 2, 0, 0);              /* supported */
    u += sub_param(usb + u, 3, &ifc, 1);           /* the CarPlay interface */
    u += sub_param(usb + u, 4, 0, 0);              /* available */
    p[k].id = 16; p[k].data = usb; p[k++].len = u;
    n = iap2_msg_build(msg, sizeof msg, IAP2_IdentificationInformation, p, k);
    if (!n) return -1;
    return cp_iap2_send(link, CP_IAP2_CONTROL_SESSION, msg, n);
}

static int send_certificate(struct cp_iap2 *link, struct cp_mfi *mfi)
{
    struct iap2_param p;
    uint8_t msg[MSGBUF];
    size_t n;
    p.id = IAP2_P_Blob; p.data = mfi->certificate; p.len = mfi->certificate_len;
    n = iap2_msg_build(msg, sizeof msg, IAP2_AuthenticationCertificate, &p, 1);
    if (!n) return -1;
    return cp_iap2_send(link, CP_IAP2_CONTROL_SESSION, msg, n);
}

static int send_response(struct cp_iap2 *link, struct cp_mfi *mfi,
                         const uint8_t *challenge, size_t clen)
{
    uint8_t digest[32], sig[64], msg[128];
    struct iap2_param p;
    size_t n;
    if (clen < 32) return -1;            /* protocol 3: the challenge is a 32-byte digest */
    memcpy(digest, challenge, 32);
    if (mfi->sign(mfi, digest, sig) != 0) return -1;
    p.id = IAP2_P_Blob; p.data = sig; p.len = sizeof sig;
    n = iap2_msg_build(msg, sizeof msg, IAP2_AuthenticationResponse, &p, 1);
    if (!n) return -1;
    return cp_iap2_send(link, CP_IAP2_CONTROL_SESSION, msg, n);
}

/* which parts of our introduction the phone did not like: numbers only */
static void rejected(const uint8_t *b, size_t n)
{
    char t[200]; size_t i = 6, k = 0, l; t[0] = 0;
    while (i + 4 <= n && k < sizeof t - 40) {
        l = (size_t)(b[i] << 8 | b[i + 1]); if (l < 4 || i + l > n) break;
        k += (size_t)snprintf(t + k, sizeof t - k, " %u (%u bytes)", b[i + 2] << 8 | b[i + 3], (unsigned)(l - 4)); i += l;
    }
    cp_note("iAP2: the iPhone REJECTED our introduction, parts:%s", t[0] ? t : " none named");
}

int cp_iap2_authenticate(struct cp_iap2 *link, struct cp_mfi *mfi, int usb_iface, int timeout_ms)
{
    uint8_t buf[MSGBUF];
    int identified = 0;
    if (!link || !mfi) return -1;

    for (;;) {
        uint8_t session = 0;
        uint16_t id = 0;
        int n = cp_iap2_recv(link, &session, buf, sizeof buf, timeout_ms);
        if (n <= 0) { cp_note("iAP2: %s, %s", n ? "link lost" : "no message in time", identified ? "after the introduction was accepted" : "before the introduction was accepted"); return -1; }
        if (session != CP_IAP2_CONTROL_SESSION) continue;
        if (iap2_msg_id(buf, (size_t)n, &id) != 0) { cp_note("iAP2: a message of %d bytes we do not understand", n); continue; }
        cp_note("iAP2 <= id 0x%04X (%d bytes)", id, n);

        switch (id) {
        case IAP2_StartIdentification:
            if (send_identification(link, usb_iface) != 0) { cp_note("iAP2: introduction not sent"); return -1; }
            cp_note("iAP2 => introduction sent (USB interface %d)", usb_iface);
            break;
        case IAP2_IdentificationAccepted:
            identified = 1;
            break;
        case IAP2_IdentificationRejected:
            rejected(buf, (size_t)n);
            return -1;
        case IAP2_RequestAuthenticationCertificate:
            if (!identified) break;
            if (send_certificate(link, mfi) != 0) { cp_note("iAP2: certificate not sent"); return -1; }
            cp_note("iAP2 => certificate sent (%u bytes)", (unsigned)mfi->certificate_len);
            break;
        case IAP2_RequestAuthenticationChallengeResponse: {
            size_t clen = 0;
            const uint8_t *ch = iap2_msg_param(buf, (size_t)n, IAP2_P_Blob, &clen);
            if (!ch || send_response(link, mfi, ch, clen) != 0) { cp_note("iAP2: could not answer the question of %u bytes", (unsigned)clen); return -1; }
            cp_note("iAP2 => question of %u bytes signed and answered", (unsigned)clen);
            break;
        }
        case IAP2_AuthenticationSucceeded:
            return 0;
        case IAP2_AuthenticationFailed:
            cp_note("iAP2: APPLE REFUSED THE IDENTITY");
            return -1;
        default:
            break;                                   /* ignore anything else for now */
        }
    }
}
