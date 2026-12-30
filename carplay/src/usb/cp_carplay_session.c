#include "cp_carplay_session.h"
#include "cp_iap2.h"
#include "cp_iap2_msg.h"

#include <string.h>

static void str_param(struct iap2_param *p, uint16_t id, const char *s)
{ p->id = id; p->data = (const uint8_t *)s; p->len = strlen(s) + 1; }   /* strings carry their 0 */

static int send_start_session(struct cp_iap2 *link, const struct cp_carplay_target *t)
{
    uint8_t msg[512], wired[80], port[4];
    struct iap2_param p[5];
    size_t n, k = 0, al;
    if (!t || !t->ip6 || !t->ip6[0] || !t->port) return -1;
    al = strlen(t->ip6) + 1;
    if (al + 4 > sizeof wired) return -1;
    /* group 0 (wired): parameter 0 = the address */
    wired[0] = 0; wired[1] = (uint8_t)(al + 4); wired[2] = wired[3] = 0;
    memcpy(wired + 4, t->ip6, al);
    p[k].id = 0; p[k].data = wired; p[k++].len = al + 4;
    port[0] = (uint8_t)(t->port >> 24); port[1] = (uint8_t)(t->port >> 16);
    port[2] = (uint8_t)(t->port >> 8);  port[3] = (uint8_t)t->port;
    p[k].id = 2; p[k].data = port; p[k++].len = 4;
    if (t->device_id)      str_param(&p[k++], 3, t->device_id);
    if (t->public_key_hex) str_param(&p[k++], 4, t->public_key_hex);
    if (t->source_version) str_param(&p[k++], 5, t->source_version);
    n = iap2_msg_build(msg, sizeof msg, IAP2_CarPlayStartSession, p, k);
    return n ? cp_iap2_send(link, CP_IAP2_CONTROL_SESSION, msg, n) : -1;
}

int cp_carplay_start(struct cp_iap2 *link, const struct cp_carplay_target *t,
                     cp_cp_trace trace, void *tctx, int timeout_ms)
{
    uint8_t buf[2048];
    int waited = 0;
    const int slice = 250;                 /* poll the link in short slices so we can bound the wait */

    if (!link) return -1;

    for (;;) {
        uint8_t session = 0;
        uint16_t id = 0;
        int n = cp_iap2_recv(link, &session, buf, sizeof buf, slice);
        if (n < 0) return -1;              /* link error */
        if (n == 0) {                      /* quiet slice */
            waited += slice;
            if (waited >= timeout_ms) {    /* no CarPlayAvailability in time: try anyway */
                return send_start_session(link, t) == 0 ? 1 : -1;
            }
            continue;
        }
        if (session != CP_IAP2_CONTROL_SESSION) continue;
        if (iap2_msg_id(buf, (size_t)n, &id) != 0) continue;
        if (trace) trace(tctx, id, (size_t)n);
        if (id == IAP2_CarPlayAvailability)
            return send_start_session(link, t) == 0 ? 0 : -1;
        /* other control traffic (power updates, etc.) is fine to ignore while we wait */
    }
}

int cp_carplay_resend(struct cp_iap2 *link, const struct cp_carplay_target *t)
{
    return link ? send_start_session(link, t) : -1;
}
