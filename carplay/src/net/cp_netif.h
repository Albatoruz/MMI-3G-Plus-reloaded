/*
 * lwIP network interface bound to the NCM link (cp_ncm). It gives the car an IPv6 link-local
 * address on the iPhone's USB-Ethernet, so TCP/UDP (and above them, AirPlay) can run over the
 * wired CarPlay connection. Raw-API / NO_SYS: the caller drives it by polling.
 *
 * Our own code; lwIP is the vendored copy in third_party/lwip.
 */
#ifndef CP_NETIF_H
#define CP_NETIF_H

#include "cp_ncm.h"
#include "lwip/netif.h"

struct cp_netif {
    struct netif nif;
    struct cp_ncm *ncm;
    unsigned char mac[6];
    unsigned tx_frames;      /* frames the stack has sent (for tests / diagnostics) */
#define CP_HELD_MAX 128
    unsigned char held[CP_HELD_MAX]; unsigned held_n, held_count, saved;      /* the newest TCP confirmation, kept while more packets wait; how many were not needed */
};

/* Call lwip_init() once before this. Adds and brings up the interface over ncm, and requests an
 * IPv6 link-local address. Returns 0 on success. */
int cp_netif_start(struct cp_netif *c, struct cp_ncm *ncm);

/* Pumps one received frame (up to timeout_ms) into lwIP and runs due timers. Call in a loop. */
int  cp_netif_poll(struct cp_netif *c, int timeout_ms);

/* 1 once a usable (preferred) IPv6 link-local address exists. */
int cp_netif_has_ip6(struct cp_netif *c);

#endif /* CP_NETIF_H */
