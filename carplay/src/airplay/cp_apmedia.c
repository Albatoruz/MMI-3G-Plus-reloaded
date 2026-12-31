#include "cp_apmedia.h"
#include "cp_appair.h"
#include "cp_bplist.h"
#include "cp_plist.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lwip/sys.h"
#define BODY_MOST 0x200000u
static void say(struct ap_media *m, const char *f, ...) { char b[200]; va_list v; if (!m->log) return; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v); m->log(b); }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void drop(struct tcp_pcb **p) { if (*p) { tcp_arg(*p, 0); tcp_recv(*p, 0); tcp_err(*p, 0); if (tcp_close(*p) != ERR_OK) tcp_abort(*p); *p = 0; } }
static void drop_l(struct tcp_pcb **p) { if (*p) { tcp_accept(*p, 0); tcp_close(*p); *p = 0; } }
static void drop_u(struct udp_pcb **p) { if (*p) { udp_remove(*p); *p = 0; } }
static struct tcp_pcb *listen_any(struct ap_media *m, tcp_accept_fn f, int *port)
{
    struct tcp_pcb *p = tcp_new_ip_type(IPADDR_TYPE_V6), *l; if (!p) return 0;
    if (tcp_bind(p, IP6_ADDR_ANY, 0) != ERR_OK || !(l = tcp_listen(p))) { tcp_close(p); return 0; }
    tcp_arg(l, m); tcp_accept(l, f); *port = l->local_port; return l;
}
static struct udp_pcb *udp_any(struct ap_media *m, udp_recv_fn f, int *port)
{ struct udp_pcb *u = udp_new_ip_type(IPADDR_TYPE_V6); if (!u) return 0; if (udp_bind(u, IP6_ADDR_ANY, 0) != ERR_OK) { udp_remove(u); return 0; } udp_recv(u, f, m); *port = u->local_port; return u; }

/* ---- event: we ask, the phone answers "200", which we only take off the line ---- */
static err_t ev_recv(void *a, struct tcp_pcb *p, struct pbuf *b, err_t e)
{ struct ap_media *m = a; (void)e; if (!b) { say(m, "event channel closed by the phone"); drop(&m->ev); return ERR_OK; } tcp_recved(p, b->tot_len); pbuf_free(b); return ERR_OK; }
static void ev_err(void *a, err_t e) { struct ap_media *m = a; say(m, "event channel lost, code %d", (int)e); m->ev = 0; }
static err_t ev_accept(void *a, struct tcp_pcb *p, err_t e)
{ struct ap_media *m = a; if (e != ERR_OK || !p) return ERR_VAL; if (m->ev) { tcp_abort(p); return ERR_ABRT; } m->ev = p; if (p->mss > CP_PHONE_MSS) p->mss = CP_PHONE_MSS; tcp_arg(p, m); tcp_recv(p, ev_recv); tcp_err(p, ev_err); tcp_nagle_disable(p); say(m, "event channel is up"); return ERR_OK; }
static int command_to(struct ap_media *m, struct pl *d, int output)
{
    static uint8_t t[1024], o[1100]; size_t bn = 0; unsigned char *b = bp_write(d, &bn); int n, r = -1; uint8_t nc[12];
    pl_free(d); if (!b || !m->ev) { free(b); return -1; }
    n = snprintf((char *)t, sizeof t, "POST /command RTSP/1.0\r\nCSeq: %d\r\nContent-Type: application/x-apple-binary-plist\r\nContent-Length: %u\r\n\r\n", ++m->cseq, (unsigned)bn);
    if (n > 0 && n + bn <= sizeof t && tcp_sndbuf(m->ev) >= n + bn + 18) {
        memcpy(t + n, b, bn); n += (int)bn; o[0] = (uint8_t)n; o[1] = (uint8_t)(n >> 8); ap_nonce_count(nc, m->ev_n);
        if (!ap_seal(m->ev_key, nc, o, 2, t, (size_t)n, o + 2) && tcp_write(m->ev, o, (u16_t)(n + 18), TCP_WRITE_FLAG_COPY) == ERR_OK) { m->ev_n++; if (output) tcp_output(m->ev); r = 0; }
    }
    free(b); return r;
}
static int command(struct ap_media *m, struct pl *d) { return command_to(m, d, 1); }
int ap_media_key(struct ap_media *m) { struct pl *d = pl_dict(); pl_set(d, "type", pl_string("forceKeyFrame")); return command(m, d); }
/* open one of the phone's screens ("maps:", "mobilephone:", "music:"), or Siri as if its button was pressed and let go. Names from the public
 * AirPlay interface; not seen working with a real iPhone yet, a wrong one is only refused. */
int ap_media_open(struct ap_media *m, const char *url)
{ struct pl *d = pl_dict(), *p = pl_dict(); pl_set(p, "url", pl_string(url)); pl_set(d, "type", pl_string("requestUI")); pl_set(d, "params", p); return command(m, d); }
int ap_media_siri(struct ap_media *m)
{ int i, r = 0; for (i = 2; i <= 3 && !r; i++) { struct pl *d = pl_dict(), *p = pl_dict(); pl_set(p, "siriAction", pl_int(i)); pl_set(d, "type", pl_string("requestSiri")); pl_set(d, "params", p); r = command(m, d); } return r; }
static struct pl *knob_report(int press, int home, int back, int x, int y, int turn)
{
    uint8_t r[4]; struct pl *d = pl_dict(); r[0] = (uint8_t)(!!press | !!home << 1 | !!back << 2); r[1] = (uint8_t)x; r[2] = (uint8_t)y; r[3] = (uint8_t)turn;
    pl_set(d, "type", pl_string("hidSendReport")); pl_set(d, "uuid", pl_string("1")); pl_set(d, "hidReport", pl_data(r, 4)); return d;
}
int ap_media_knob(struct ap_media *m, int press, int home, int back, int x, int y, int turn)
{ return command(m, knob_report(press, home, back, x, y, turn)); }
/* One movement and its release in one TCP output. On a slow USB NCM link two separate commands can reach the iPhone hundreds of ms apart;
 * for the press that is a long press (Siri) instead of a click. Room for both is checked first: no press without its release. */
int ap_media_knob_pair(struct ap_media *m, int press, int home, int back, int x, int y, int turn)
{
    int r;
    if (!m->ev) return -1;
    if (tcp_sndbuf(m->ev) < 1600 || tcp_sndqueuelen(m->ev) > 80) return -1;
    r = command_to(m, knob_report(press, home, back, x, y, turn), 0);
    if (r) return -1;
    r = command_to(m, knob_report(0, 0, 0, 0, 0, 0), 1);
    if (r) tcp_output(m->ev);                  /* the press is queued already; send it rather than leave it in the buffer */
    return r;
}

/* ---- timing: 32 bytes: 80, kind (210 question, 211 answer), 0007, 0, three times (asked, got, sent) ---- */
static void put_time(uint8_t *p) { uint32_t t = sys_now(), s = 2208988800u + 1700000000u + t / 1000, f = (uint32_t)((uint64_t)(t % 1000) * 4294967296ULL / 1000); int i; for (i = 0; i < 4; i++) { p[i] = (uint8_t)(s >> (24 - 8 * i)); p[4 + i] = (uint8_t)(f >> (24 - 8 * i)); } }
static void send32(struct udp_pcb *u, const uint8_t *b, const ip_addr_t *to, u16_t port) { struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, 32, PBUF_RAM); if (!p) return; pbuf_take(p, b, 32); udp_sendto(u, p, to, port); pbuf_free(p); }
static void time_recv(void *a, struct udp_pcb *u, struct pbuf *b, const ip_addr_t *from, u16_t port)
{
    uint8_t q[32], r[32]; (void)a;
    if (pbuf_copy_partial(b, q, 32, 0) == 32 && q[1] == 210) { memset(r, 0, 32); r[0] = 0x80; r[1] = 211; r[2] = q[2]; r[3] = q[3]; memcpy(r + 8, q + 24, 8); put_time(r + 16); put_time(r + 24); send32(u, r, from, port); }
    pbuf_free(b);
}
void ap_media_tick(struct ap_media *m)
{
    uint8_t q[32]; if (!m->time || !m->phone_time || sys_now() - m->asked < 1000) return;
    m->asked = sys_now(); memset(q, 0, 32); q[0] = 0x80; q[1] = 210; q[3] = 7; put_time(q + 24); send32(m->time, q, &m->phone, (u16_t)m->phone_time);
}
static void no_recv(void *a, struct udp_pcb *u, struct pbuf *b, const ip_addr_t *f, u16_t p) { struct ap_media *m = a; (void)f; (void)p; if (u != m->keep) m->sound_packets++; pbuf_free(b); }

/* ---- screen ---- */
static void config(struct ap_media *m)
{
    uint8_t *b = m->body, *e = b + m->bn, *o; unsigned i, k, n, w = 0; int pass;
    for (i = 0; i + 4 <= m->bn && memcmp(b + i, "avcC", 4); i++) ;       /* inside a sample description, or bare */
    if (i + 4 <= m->bn) b += i + 4;
    if (m->bn == 0) return;                                               /* an empty one comes first after a pause */
    if (e - b < 7 || b[0] != 1 || (b[4] & 3) != 3) { say(m, "parameter sets not understood (%u bytes; is it H.265?)", m->bn); m->bad++; return; }
    if (!(o = malloc(m->bn + 64))) return;
    say(m, "picture format: H.264 profile %d, level %d", b[1], b[3]);
    for (b += 5, pass = 0; pass < 2; pass++) {
        if (b >= e) break;
        for (n = *b++ & (pass ? 255 : 31); n; n--) { if (e - b < 2) goto out; k = b[0] << 8 | b[1]; b += 2; if (k > (unsigned)(e - b) || w + 4 + k > m->bn + 64) goto out; memcpy(o + w, "\0\0\0\1", 4); memcpy(o + w + 4, b, k); w += 4 + k; b += k; }
    }
    m->configs++; if (m->video) m->video(m->vctx, o, (int)w, 1);
out: free(o);
}
static int picture(struct ap_media *m)
{
    uint8_t nc[12]; unsigned n, i, k;
    ap_nonce_count(nc, m->sc_n++); if (m->bn < 16 || ap_open_big(m->sc_key, nc, m->head, 128, m->body, m->bn, m->body)) { say(m, "picture %lu does not decrypt: stream closed", m->pictures + 1); m->bad++; return -1; }
    n = m->bn - 16;
    for (i = 0; i + 4 <= n; i += 4 + k) { k = (unsigned)m->body[i] << 24 | m->body[i + 1] << 16 | m->body[i + 2] << 8 | m->body[i + 3]; if (k > n - i - 4) break; }
    if (i != n) { m->bad++; return 0; }                                    /* lengths do not add up: left out */
    for (i = 0; i < n; i += 4 + k) { k = (unsigned)m->body[i] << 24 | m->body[i + 1] << 16 | m->body[i + 2] << 8 | m->body[i + 3]; memcpy(m->body + i, "\0\0\0\1", 4); }
    m->last_ms = sys_now(); if (!m->pictures++) { m->first_ms = m->last_ms; say(m, "FIRST PICTURE from the phone: %u bytes", n); }
    m->picture_bytes += n; if (m->video) m->video(m->vctx, m->body, (int)n, 0);
    return 0;
}
static int feed(struct ap_media *m, const uint8_t *p, unsigned n)
{
    while (n) {
        unsigned k;
        if (m->hn < 128) { k = 128 - m->hn; if (k > n) k = n; memcpy(m->head + m->hn, p, k); m->hn += k; p += k; n -= k; if (m->hn < 128) break;
            m->blen = le32(m->head); m->bn = 0; if (m->blen > BODY_MOST) { say(m, "screen stream: a body of %u bytes?", m->blen); return -1; }
            if (m->blen > m->cap) { uint8_t *b = realloc(m->body, m->blen); if (!b) return -1; m->body = b; m->cap = m->blen; } }
        k = m->blen - m->bn; if (k > n) k = n; if (k) memcpy(m->body + m->bn, p, k); m->bn += k; p += k; n -= k;
        if (m->bn == m->blen) { if (m->head[4] == 1) config(m); else if (m->head[4] == 0 && picture(m)) return -1; m->hn = 0; }
    }
    return 0;
}
static err_t sc_recv(void *a, struct tcp_pcb *p, struct pbuf *b, err_t e)
{
    struct ap_media *m = a; struct pbuf *q; int r = 0; (void)e;
    if (!b) { say(m, "screen stream closed by the phone after %lu pictures", m->pictures); drop(&m->sc); return ERR_OK; }
    for (q = b; q && !r; q = q->next) r = feed(m, q->payload, q->len);
    tcp_recved(p, b->tot_len); pbuf_free(b);
    if (r) { tcp_arg(p, 0); tcp_recv(p, 0); tcp_err(p, 0); m->sc = 0; tcp_abort(p); return ERR_ABRT; }
    return ERR_OK;
}
static void sc_err(void *a, err_t e) { struct ap_media *m = a; say(m, "screen stream lost, code %d, after %lu pictures", (int)e, m->pictures); m->sc = 0; }
static err_t sc_accept(void *a, struct tcp_pcb *p, err_t e)
{ struct ap_media *m = a; if (e != ERR_OK || !p) return ERR_VAL; if (m->sc) { tcp_abort(p); return ERR_ABRT; } m->sc = p; m->hn = m->bn = 0; m->sc_n = 0; tcp_arg(p, m); tcp_recv(p, sc_recv); tcp_err(p, sc_err); say(m, "screen stream is up"); return ERR_OK; }

/* ---- what cp_airplay asks for ---- */
static void ch_close(void *c, int type)
{
    struct ap_media *m = c; int i;
    if (!type || type == 110) { drop(&m->sc); drop_l(&m->sc_l); }
    for (i = 0; i < 4; i++) if (m->snd[i][0] && (!type || m->snd_type[i] == type)) { drop_u(&m->snd[i][0]); drop_u(&m->snd[i][1]); }
    if (!type) { drop(&m->ev); drop_l(&m->ev_l); drop_u(&m->time); drop_u(&m->keep); m->phone_time = 0; }
}
static int ch_session(void *c, int phone, int *ev, int *ti, int *keep)
{
    struct ap_media *m = c; ch_close(m, 0); m->phone_time = phone; m->ev_n = 0; m->cseq = 0;
    if (ap_hkdf(m->pair->shared, 32, "Events-Salt", "Events-Write-Encryption-Key", m->ev_key)) return -1;       /* named from the phone's side */
    m->ev_l = listen_any(m, ev_accept, ev); m->time = udp_any(m, time_recv, ti); if (*keep) { *keep = 0; m->keep = udp_any(m, no_recv, keep); }
    if (!m->ev_l || !m->time) { ch_close(m, 0); return -1; } return 0;
}
static int ch_stream(void *c, int type, const uint8_t key[32], int *data, int *control)
{
    struct ap_media *m = c; int i; ch_close(m, type);
    if (type == 110) { memcpy(m->sc_key, key, 32); return (m->sc_l = listen_any(m, sc_accept, data)) ? 0 : -1; }
    if (type < 100 || type > 102) return -1;
    for (i = 0; i < 4 && m->snd[i][0]; i++) ; if (i == 4) return -1;
    m->snd_type[i] = type; m->snd[i][0] = udp_any(m, no_recv, data); m->snd[i][1] = udp_any(m, no_recv, control); return m->snd[i][0] && m->snd[i][1] ? 0 : -1;
}
void ap_media_init(struct ap_media *m, struct ap_pair *pair, void (*video)(void *, const uint8_t *, int, int), void *vctx, void (*log)(const char *))
{ memset(m, 0, sizeof *m); m->pair = pair; m->video = video; m->vctx = vctx; m->log = log; m->ch.session = ch_session; m->ch.stream = ch_stream; m->ch.close = ch_close; m->ch.ctx = m; }
