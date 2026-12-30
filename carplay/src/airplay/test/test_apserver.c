/*
 * Real TCP round-trip for the AirPlay control server (cp_apserver) over lwIP, single-threaded.
 * lwIP's loopback interface (::1) lets one process be both ends without threads: the server listens
 * and a small client connects to ::1 and sends "GET /info"; both are stepped by one pump (process
 * loopback + run timers). This drives lwIP's actual TCP path - SYN/accept, data segments, acks,
 * close - with our server and the cp_airplay handler on top, proving AirPlay control runs over the
 * same IP/TCP stack we bring up on the car (there the transport is the NCM USB-Ethernet link).
 * Exits 0 only on success.
 */
#include "cp_apserver.h"
#include "cp_airplay.h"
#include "cp_bplist.h"
#include "cp_plist.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/timeouts.h"
#include "lwip/tcp.h"
#include "lwip/ip_addr.h"

#define PORT 7000

enum { C_INIT, C_CONNECTING, C_CONNECTED, C_SENT, C_DONE, C_FAILED };

struct client {
    struct tcp_pcb *pcb;
    int state;
    uint8_t resp[4096];
    size_t resplen;
};

static struct client g_client;

static err_t cl_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    struct client *c = arg;
    size_t n, he, i, clen;
    if (p == NULL) { if (c->state != C_DONE) c->state = C_FAILED; return ERR_OK; }
    if (err != ERR_OK) { pbuf_free(p); c->state = C_FAILED; return err; }
    n = p->tot_len;
    if (c->resplen + n > sizeof c->resp) n = sizeof c->resp - c->resplen;
    pbuf_copy_partial(p, c->resp + c->resplen, (u16_t)n, 0);
    c->resplen += n;
    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    he = 0;
    for (i = 0; i + 4 <= c->resplen; i++)
        if (!memcmp(c->resp + i, "\r\n\r\n", 4)) { he = i + 4; break; }
    if (he) {
        const char *cl = strstr((char *)c->resp, "Content-Length:");
        clen = cl ? (size_t)strtoul(cl + 15, NULL, 10) : 0;
        if (c->resplen >= he + clen) {
            c->state = C_DONE;
            tcp_close(pcb);
            c->pcb = NULL;
        }
    }
    return ERR_OK;
}

static void cl_err(void *arg, err_t err) { struct client *c = arg; (void)err; c->pcb = NULL; if (c->state != C_DONE) c->state = C_FAILED; }

static err_t cl_connected(void *arg, struct tcp_pcb *pcb, err_t err)
{ struct client *c = arg; (void)pcb; c->state = (err == ERR_OK) ? C_CONNECTED : C_FAILED; return ERR_OK; }

static void client_tick(struct client *c)
{
    if (c->state == C_INIT) {
        ip_addr_t dst = IPADDR6_INIT_HOST(0, 0, 0, 0x00000001UL);   /* ::1 */
        c->pcb = tcp_new_ip_type(IPADDR_TYPE_V6);
        if (!c->pcb) { c->state = C_FAILED; return; }
        tcp_bind(c->pcb, &dst, 0);        /* local = ::1, so routing matches the loopback netif by source */
        tcp_arg(c->pcb, c);
        tcp_recv(c->pcb, cl_recv);
        tcp_err(c->pcb, cl_err);
        if (tcp_connect(c->pcb, &dst, PORT, cl_connected) != ERR_OK) c->state = C_FAILED;
        else c->state = C_CONNECTING;
    } else if (c->state == C_CONNECTED && c->pcb) {
        static const char req[] = "GET /info RTSP/1.0\r\nCSeq: 1\r\nContent-Length: 0\r\n\r\n";
        if (tcp_write(c->pcb, req, (u16_t)(sizeof req - 1), TCP_WRITE_FLAG_COPY) == ERR_OK) {
            tcp_output(c->pcb);
            c->state = C_SENT;
        }
    }
}

static void pump(void *ctx)
{
    (void)ctx;
    sys_check_timeouts();
    netif_poll_all();            /* deliver queued loopback traffic (::1) */
    client_tick(&g_client);
}

static int g_traced;
static void count_trace(void *tctx, const struct cp_rtsp_req *req) { (void)tctx; (void)req; g_traced++; }

int main(void)
{
    struct airplay ap;
    struct cp_apserver srv;
    struct pl *info;
    long long w = 0, h = 0;
    int served, fails = 0;

    printf("== AirPlay control server over lwIP TCP (loopback ::1)\n");
    lwip_init();                 /* brings up the loopback interface at ::1 */
    airplay_init(&ap, "Audi MMI 3G+", 800, 480);
    airplay_set_trace(&ap, count_trace, NULL);
    memset(&g_client, 0, sizeof g_client);
    g_client.state = C_INIT;

    if (cp_apserver_start(&srv, &ap, PORT, pump, NULL) != 0) { printf("RESULT: FAIL (apserver start)\n"); return 1; }
    printf("  listening on [::]:%d; client connects to ::1 and sends GET /info\n", PORT);

    served = cp_apserver_run(&srv, 3000);
    printf("  requests served: %d\n", served);
    printf("  client: %s\n", g_client.state == C_DONE ? "got full response" :
           g_client.state == C_FAILED ? "FAILED" : "incomplete");

    if (served < 1) fails++;
    if (g_client.state != C_DONE) fails++;
    printf("  request trace fired: %d time(s)\n", g_traced);
    if (g_traced < 1) fails++;   /* the diagnostic card relies on this to capture the iPhone's requests */

    {
        size_t j, he = 0;
        for (j = 0; j + 4 <= g_client.resplen; j++)
            if (!memcmp(g_client.resp + j, "\r\n\r\n", 4)) { he = j + 4; break; }
        info = (he && g_client.resplen > he) ? bp_read(g_client.resp + he, g_client.resplen - he) : NULL;
    }
    if (info) {
        const struct pl *disps = pl_get(info, "displays");
        const struct pl *d0 = disps ? pl_child_at(disps, 0) : NULL;
        if (d0) { pl_get_int(d0, "widthPixels", &w); pl_get_int(d0, "heightPixels", &h); }
        printf("  /info display: %lld x %lld\n", w, h);
        pl_free(info);
    } else {
        printf("  /info body did not parse as a binary plist\n");
    }
    if (w != 800 || h != 480) fails++;

    cp_apserver_stop(&srv);
    printf("RESULT: %s\n", fails ? "FAIL" :
           "PASS (an iPhone-side TCP connection reaches our AirPlay server and gets /info over lwIP TCP)");
    return fails ? 1 : 0;
}
