/* lwIP netif bound to cp_ncm. See cp_netif.h. Our own code. */
#include "cp_netif.h"

#include <string.h>

#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/timeouts.h"
#include "lwip/ethip6.h"
#include "lwip/ip6_addr.h"
#include "netif/ethernet.h"

#define CP_NETIF_MTU 1500
#define CP_FRAME_MAX 1600

/* lwIP -> NCM: flatten the pbuf chain and send it as one Ethernet frame. */
static err_t cp_linkoutput(struct netif *n, struct pbuf *p)
{
    struct cp_netif *c = n->state;
    uint8_t buf[CP_FRAME_MAX];
    if (p->tot_len > sizeof buf) return ERR_IF;
    pbuf_copy_partial(p, buf, p->tot_len, 0);
    if (cp_ncm_send_frame(c->ncm, buf, p->tot_len) != 0) return ERR_IF;
    c->tx_frames++;
    return ERR_OK;
}

static err_t cp_netif_init_cb(struct netif *n)
{
    struct cp_netif *c = n->state;
    n->name[0] = 'c'; n->name[1] = 'p';
    n->mtu = CP_NETIF_MTU;
    n->hwaddr_len = 6;
    memcpy(n->hwaddr, c->mac, 6);
    n->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHERNET | NETIF_FLAG_MLD6;
    n->linkoutput = cp_linkoutput;
    n->output_ip6 = ethip6_output;
    return ERR_OK;
}

int cp_netif_start(struct cp_netif *c, struct cp_ncm *ncm)
{
    if (!c || !ncm) return -1;
    c->ncm = ncm;
    c->tx_frames = 0;
    /* a locally administered MAC (the x2 bit set, not a real vendor address) */
    c->mac[0] = 0x02; c->mac[1] = 0x4d; c->mac[2] = 0x4d;
    c->mac[3] = 0x49; c->mac[4] = 0x00; c->mac[5] = 0x01;

    if (!netif_add(&c->nif, c, cp_netif_init_cb, ethernet_input)) return -1;
    netif_set_default(&c->nif);
    c->nif.ip6_autoconfig_enabled = 1;
    netif_create_ip6_linklocal_address(&c->nif, 1);
    netif_set_link_up(&c->nif);
    netif_set_up(&c->nif);
    return 0;
}

int cp_netif_poll(struct cp_netif *c, int timeout_ms)
{
    uint8_t frame[CP_FRAME_MAX];
    int r;
    if (!c) return -1;
    r = cp_ncm_recv_frame(c->ncm, frame, sizeof frame, timeout_ms);
    if (r > 0) {
        struct pbuf *p = pbuf_alloc(PBUF_RAW, (u16_t)r, PBUF_POOL);
        if (p) {
            pbuf_take(p, frame, (u16_t)r);
            if (c->nif.input(p, &c->nif) != ERR_OK) pbuf_free(p);
        }
    }
    sys_check_timeouts();
    return r > 0 ? 1 : r;
}

int cp_netif_has_ip6(struct cp_netif *c)
{
    int i;
    if (!c) return 0;
    for (i = 0; i < LWIP_IPV6_NUM_ADDRESSES; i++)
        if (ip6_addr_ispreferred(netif_ip6_addr_state(&c->nif, i)))
            return 1;
    return 0;
}
