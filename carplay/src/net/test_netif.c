/*
 * Offline test of the lwIP IP stack over the NCM link: lwip_init, add our netif bound to cp_ncm
 * (over an NTB-echoing fake), bring it up, and pump it. On bring-up lwIP must emit IPv6 traffic
 * (MLD reports and a duplicate-address-detection neighbour solicitation) through our link, and it
 * must assign an IPv6 link-local address. Proves the stack is wired to the NCM transport and runs.
 * The real iPhone's responses are confirmed on the car. Exits 0 only on success.
 */
#include "cp_netif.h"
#include "cp_ncm.h"

#include <stdio.h>

#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/ip6_addr.h"

void cp_ncm_fake_io(struct cp_ncm_io *io);

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN     /* keep winsock out so it doesn't clash with lwIP's htonl */
#include <windows.h>
static void msleep(int ms) { Sleep(ms); }
#else
#include <time.h>
static void msleep(int ms) { struct timespec t; t.tv_sec = ms / 1000; t.tv_nsec = (long)(ms % 1000) * 1000000L; nanosleep(&t, 0); }
#endif

int main(void)
{
    struct cp_ncm_io io;
    struct cp_ncm *ncm;
    struct cp_netif c;
    int i, has_ll = 0, fails = 0;

    printf("== lwIP over NCM (IPv6)\n");
    lwip_init();
    cp_ncm_fake_io(&io);
    ncm = cp_ncm_open(&io);
    if (!ncm) { printf("RESULT: FAIL (cp_ncm_open)\n"); return 1; }

    if (cp_netif_start(&c, ncm) != 0) { printf("RESULT: FAIL (netif start)\n"); return 1; }
    printf("  netif up; pumping timers...\n");
    for (i = 0; i < 80; i++) {
        cp_netif_poll(&c, 5);
        msleep(25);                 /* let wall-clock time pass so ND/MLD timers fire */
        if (!has_ll) {
            int a;
            for (a = 0; a < LWIP_IPV6_NUM_ADDRESSES; a++)
                if (!ip6_addr_isinvalid(netif_ip6_addr_state(&c.nif, a))) { has_ll = 1; break; }
        }
    }

    printf("  frames the stack sent on the link: %u\n", c.tx_frames);
    printf("  IPv6 link-local address assigned: %s\n", has_ll ? "yes" : "no");
    if (c.tx_frames == 0) { printf("  (expected the stack to emit MLD/ND traffic)\n"); fails++; }
    if (!has_ll) fails++;

    printf("RESULT: %s\n", fails ? "FAIL" :
           "PASS (lwIP runs over the NCM link and takes an IPv6 address; AirPlay rides on this next)");
    return fails ? 1 : 0;
}
