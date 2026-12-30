/*
 * AirPlay control server over lwIP (raw/callback TCP, NO_SYS). In wired CarPlay the head unit is the
 * AirPlay *receiver*: after the IP link is up (cp_netif over the NCM USB link), the iPhone opens a TCP
 * connection to the car and drives the RTSP/HTTP control exchange. This module owns the listening pcb,
 * accepts one control connection, and bridges its byte stream to cp_rtsp_serve_one + the cp_airplay
 * handler, so all the protocol logic we already test off-car now runs over a real TCP socket.
 *
 * Single-threaded cooperative design: the owner supplies a `pump` that advances lwIP (poll the link
 * netif + run timers). cp_apserver_run() blocks serving the one control connection, pumping while it
 * waits for bytes; on the PC test the same pump also steps a loopback client, giving a genuine
 * round-trip through lwIP's TCP without threads. Our own code; lwIP is the vendored copy.
 */
#ifndef CP_APSERVER_H
#define CP_APSERVER_H

#include <stddef.h>
#include <stdint.h>

#include "cp_airplay.h"
#include "lwip/tcp.h"

#define CP_AP_RX 34000         /* an encrypted piece is up to 16 KB */

typedef void (*cp_ap_pump)(void *ctx);   /* advance lwIP: netif_poll(link) + sys_check_timeouts() */

struct cp_apserver {
    struct tcp_pcb *lpcb;      /* listening pcb */
    struct tcp_pcb *conn;      /* the active control connection, or NULL */
    uint8_t rx[CP_AP_RX];
    size_t rxlen;
    uint8_t plain[34000]; size_t pn;                      /* decrypted, not yet read */
    int enc, broken; uint8_t rk[32], wk[32]; uint64_t rn, wn;      /* after pair-verify */
    ip_addr_t peer; void (*on_connect)(void *pump_ctx, const ip_addr_t *peer);
    volatile int stop;         /* set it (from the pump): cp_apserver_run ends */
    int conn_closed;           /* the peer closed / errored */
    cp_ap_pump pump;
    void *pump_ctx;
    struct airplay *ap;        /* the request handler context */
};

/* Start listening on [::]:port. Returns 0 on success. lwip_init() and the link netif come first. */
int  cp_apserver_start(struct cp_apserver *s, struct airplay *ap, uint16_t port,
                       cp_ap_pump pump, void *pump_ctx);

/* Serve the one control connection until the peer closes or `idle_timeout_ms` passes with no request.
 * Pumps lwIP while waiting. Returns the number of requests served (>=0), or <0 on a setup error. */
int  cp_apserver_run(struct cp_apserver *s, int idle_timeout_ms);

void cp_apserver_stop(struct cp_apserver *s);

#endif /* CP_APSERVER_H */
