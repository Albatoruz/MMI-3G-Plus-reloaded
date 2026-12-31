#include "cp_apserver.h"
#include "cp_rtsp.h"
#include "cp_appair.h"
#include "../cp_note.h"

#include <string.h>

#include "lwip/tcp.h"
#include "lwip/pbuf.h"
#include "lwip/ip_addr.h"
#include "lwip/sys.h"        /* sys_now() */

/* ---- lwIP raw-API callbacks ------------------------------------------------------------ */

static void conn_err_cb(void *arg, err_t err)
{
    struct cp_apserver *s = arg;
    cp_note("AirPlay: control connection lost, code %d", (int)err);
    s->conn = NULL;            /* lwIP has freed the pcb */
    s->conn_closed = 1;
}

static err_t conn_recv_cb(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    struct cp_apserver *s = arg;
    size_t n;

    if (p == NULL) {           /* peer closed */
        s->conn_closed = 1;
        return ERR_OK;
    }
    if (err != ERR_OK) {
        pbuf_free(p);
        return err;
    }
    n = p->tot_len;
    if (n > sizeof s->rx - s->rxlen)
        return ERR_MEM;        /* no room now: lwIP keeps it and offers it again */
    pbuf_copy_partial(p, s->rx + s->rxlen, (u16_t)n, 0);
    s->rxlen += n;
    tcp_recved(pcb, (u16_t)n); /* open the window for what we took */
    pbuf_free(p);
    return ERR_OK;
}

static err_t accept_cb(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    struct cp_apserver *s = arg;
    if (err != ERR_OK || newpcb == NULL)
        return ERR_VAL;
    if (s->conn != NULL) {     /* one control connection at a time */
        cp_note("AirPlay: a second control connection was turned away");
        tcp_abort(newpcb);
        return ERR_ABRT;
    }
    s->conn = newpcb;
    s->conn_closed = 0;
    s->rxlen = s->pn = 0; s->enc = 0; s->rn = s->wn = 0; s->peer = newpcb->remote_ip;
    tcp_arg(newpcb, s);
    tcp_recv(newpcb, conn_recv_cb);
    tcp_err(newpcb, conn_err_cb);
    if (newpcb->mss > CP_PHONE_MSS) newpcb->mss = CP_PHONE_MSS;      /* small packets to the phone, see CP_MUX_SEG; what it sends us stays large */
    tcp_nagle_disable(newpcb); /* control replies should go out promptly */
    return ERR_OK;
}

/* ---- the cp_rtsp byte transport over the active connection ----------------------------- */

/* whole encrypted pieces ([length][sealed][tag]) from rx to plain; -1 = one does not open */
static int open_pieces(struct cp_apserver *s)
{
    uint8_t nc[12]; size_t k;
    while (s->rxlen >= 2 && s->rxlen >= (k = s->rx[0] | s->rx[1] << 8) + 18 && s->pn + k <= sizeof s->plain) {
        if (k > 16384) return -1;
        ap_nonce_count(nc, s->rn++);
        if (ap_open(s->rk, nc, s->rx, 2, s->rx + 2, k + 16, s->plain + s->pn)) return -1;
        s->pn += k; memmove(s->rx, s->rx + k + 18, s->rxlen - k - 18); s->rxlen -= k + 18;
    }
    return 0;
}
static int io_read(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms)
{
    struct cp_apserver *s = ctx;
    u32_t start = sys_now();
    size_t n;

    for (;;) {
        if (s->enc && open_pieces(s)) { s->broken = 1; return -1; }
        if (s->pn) {
            n = s->pn < maxlen ? s->pn : maxlen; memcpy(buf, s->plain, n); memmove(s->plain, s->plain + n, s->pn - n); s->pn -= n; return (int)n;
        }
        if (!s->enc && s->rxlen) {
            n = s->rxlen < maxlen ? s->rxlen : maxlen; memcpy(buf, s->rx, n); memmove(s->rx, s->rx + n, s->rxlen - n); s->rxlen -= n; return (int)n;
        }
        if (s->conn_closed)
            return -1;
        if (s->stop) return -1;
        s->pump(s->pump_ctx);
        if (!s->rxlen && (sys_now() - start) >= (u32_t)timeout_ms)
            return 0;          /* timed out with no data */
        if (s->rxlen && (sys_now() - start) >= (u32_t)timeout_ms + 5000)
            return 0;          /* half a piece and nothing more */
    }
}
static void io_unread(void *ctx, const uint8_t *b, size_t n)      /* belongs to the next request */
{ struct cp_apserver *s = ctx; if (s->pn + n > sizeof s->plain) return; memmove(s->plain + n, s->plain, s->pn); memcpy(s->plain, b, n); s->pn += n; }

static int put(struct cp_apserver *s, const uint8_t *b, size_t n)
{
    u32_t t = sys_now();
    while (n) {
        size_t k; if (!s->conn || s->conn_closed || sys_now() - t > 5000) return -1;
        k = tcp_sndbuf(s->conn); if (k > n) k = n; if (k > 1024) k = 1024;      /* 43 small packets: lwIP queues 128 at most */
        if (k && tcp_write(s->conn, b, (u16_t)k, TCP_WRITE_FLAG_COPY) == ERR_OK) { b += k; n -= k; }
        if (s->conn) { if (s->conn->cwnd < CP_PHONE_CWND) s->conn->cwnd = CP_PHONE_CWND; tcp_output(s->conn); }
        if (n) s->pump(s->pump_ctx);
    }
    return 0;
}
static int io_write(void *ctx, const uint8_t *buf, size_t len)
{
    struct cp_apserver *s = ctx; static uint8_t o[4096 + 18]; uint8_t nc[12];
    if (!s->enc) return put(s, buf, len);
    while (len) {
        size_t k = len > 4096 ? 4096 : len; o[0] = (uint8_t)k; o[1] = (uint8_t)(k >> 8); ap_nonce_count(nc, s->wn++);
        if (ap_seal(s->wk, nc, o, 2, buf, k, o + 2) || put(s, o, k + 18)) return -1;
        buf += k; len -= k;
    }
    return 0;
}

/* ---- public API ------------------------------------------------------------------------ */

int cp_apserver_start(struct cp_apserver *s, struct airplay *ap, uint16_t port,
                      cp_ap_pump pump, void *pump_ctx)
{
    struct tcp_pcb *p;

    memset(s, 0, sizeof *s);
    s->ap = ap;
    s->pump = pump;
    s->pump_ctx = pump_ctx;

    p = tcp_new_ip_type(IPADDR_TYPE_V6);
    if (!p)
        return -1;
    if (tcp_bind(p, IP6_ADDR_ANY, port) != ERR_OK) {
        tcp_close(p);
        return -1;
    }
    p = tcp_listen(p);         /* returns a smaller listen pcb */
    if (!p)
        return -1;
    s->lpcb = p;
    tcp_arg(p, s);
    tcp_accept(p, accept_cb);
    return 0;
}

int cp_apserver_run(struct cp_apserver *s, int idle_timeout_ms)
{
    struct cp_rtsp_io io;
    u32_t start;
    int served = 0, r;

    /* wait for the iPhone to open the control connection */
    start = sys_now();
    while (s->conn == NULL && !s->conn_closed) {
        s->pump(s->pump_ctx);
        if ((sys_now() - start) >= (u32_t)idle_timeout_ms)
            return 0;
    }
    if (s->conn == NULL)
        return 0;

    io.read = io_read;
    io.write = io_write;
    io.ctx = s;
    io.unread = io_unread;
    airplay_connection(s->ap); if (s->on_connect) s->on_connect(s->pump_ctx, &s->peer);
    for (;;) {
        r = cp_rtsp_serve_one(&io, airplay_rtsp_handler, s->ap, idle_timeout_ms);
        if (r < 0)
            { cp_note("AirPlay: control connection ends: %s", s->broken ? "a piece does not decrypt" : s->conn_closed ? "closed by the iPhone" : s->stop ? "we stop" : "no answer possible or nothing came"); break; }
        served++;
        if (!s->enc && s->ap->pair && s->ap->pair->verified) {     /* the answer went out in the clear; from here on everything is encrypted */
            if (ap_hkdf(s->ap->pair->shared, 32, "Control-Salt", "Control-Write-Encryption-Key", s->rk) || ap_hkdf(s->ap->pair->shared, 32, "Control-Salt", "Control-Read-Encryption-Key", s->wk)) break;
            s->enc = 1;
        }
        if (s->conn_closed)
            break;
    }
    if (s->conn) { tcp_arg(s->conn, NULL); tcp_recv(s->conn, NULL); tcp_err(s->conn, NULL); if (tcp_close(s->conn) != ERR_OK) tcp_abort(s->conn); s->conn = NULL; }
    s->conn_closed = 0;        /* ready for the next connection */
    airplay_connection(s->ap);
    return served;
}

void cp_apserver_stop(struct cp_apserver *s)
{
    if (s->conn) {
        tcp_arg(s->conn, NULL);
        tcp_recv(s->conn, NULL);
        tcp_err(s->conn, NULL);
        tcp_close(s->conn);
        s->conn = NULL;
    }
    if (s->lpcb) {
        tcp_close(s->lpcb);
        s->lpcb = NULL;
    }
}
