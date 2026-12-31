/*
 * lwIP configuration for CarPlay-over-USB on the MMI. Bare-metal style: NO_SYS (raw API, no
 * threads), IPv6-only (the iPhone's USB-Ethernet link uses IPv6 link-local), TCP + UDP over
 * Ethernet. This is the IP stack that runs on top of the NCM link (cp_ncm / cp_usb_ncm); AirPlay
 * runs on top of it. Our own config file; lwIP itself is the vendored copy in third_party/lwip.
 */
#ifndef CP_LWIPOPTS_H
#define CP_LWIPOPTS_H

/* No OS: raw/callback API only. */
#define NO_SYS                      1
#define SYS_LIGHTWEIGHT_PROT        0
#define LWIP_NETCONN                0
#define LWIP_SOCKET                 0
#define LWIP_SINGLE_NETIF           0          /* the USB-Ethernet link plus a loopback interface (::1);
                                               * multi-netif is standard lwIP, negligible cost */
#define LWIP_TIMERS                 1          /* IPv6 ND needs timers */

/* Memory (lwIP's own heap and pools). */
#define MEM_LIBC_MALLOC             0
#define MEM_ALIGNMENT               4
#define MEM_SIZE                    (96 * 1024)
#define MEMP_NUM_PBUF               32
#define MEMP_NUM_TCP_PCB            10
#define MEMP_NUM_UDP_PCB            12
#define MEMP_NUM_TCP_SEG            256        /* >= TCP_SND_QUEUELEN (lwIP sanity check) */
#define PBUF_POOL_SIZE              64

/* Protocols: IPv6 only. */
#define LWIP_IPV4                   0
#define LWIP_IPV6                   1
#define LWIP_IPV6_AUTOCONFIG        1          /* SLAAC / link-local */
#define LWIP_IPV6_ND                1
#define LWIP_IPV6_SCOPES            0          /* one external link (the NCM USB-Ethernet); no zones needed,
                                               * and it lets ::1 loopback route without a zone */
#define LWIP_IPV6_DUP_DETECT_ATTEMPTS 0        /* point-to-point USB link to the iPhone: no DAD needed,
                                               * link-local is usable at once (also keeps the offline test clean) */
#define LWIP_IPV6_MLD               1
#define LWIP_ICMP6                  1
#define LWIP_IPV6_NUM_ADDRESSES     3
#define IPV6_FRAG_COPYHEADER        1          /* needed on 64-bit hosts (PC test); harmless on SH4 */

#define LWIP_ARP                    0
#define LWIP_ETHERNET               1
#define LWIP_DHCP                   0
#define LWIP_DNS                    0
#define LWIP_RAW                    1
#define LWIP_UDP                    1
#define LWIP_TCP                    1

/* TCP sizing for AirPlay streams. */
#define TCP_MSS                     1440
#define TCP_WND                     (32 * TCP_MSS)     /* a key picture is 40 to 80 KB */
#define TCP_SND_BUF                 (8 * TCP_MSS)
#define TCP_SND_QUEUELEN            128        /* many small packets, see CP_PHONE_MSS */
/* Blocks of up to 128 bytes hardly ever stand on the way to the iPhone, those of 129 to 256 four times in ten (test12). 28 bytes NCM,
 * 14 Ethernet, 40 IPv6, 20 TCP: 24 of ours fit well. */
#define CP_PHONE_MSS                24
#define CP_PHONE_CWND               2048       /* one cable, no other traffic: a lost packet is no reason to slow down */
#define LWIP_NETIF_TX_SINGLE_PBUF   1

/* Checksums computed in software (the NCM link gives us no offload). */
#define CHECKSUM_GEN_ICMP6          1
#define CHECKSUM_CHECK_ICMP6        1
#define CHECKSUM_CHECK_TCP          0          /* USB checks every packet, and AirPlay's encryption every byte: a third time costs too much */
#define CHECKSUM_CHECK_UDP          0

/* Callbacks we use to learn when the link has an address. */
#define LWIP_NETIF_STATUS_CALLBACK  1
#define LWIP_NETIF_LINK_CALLBACK    1
#define LWIP_NETIF_LOOPBACK         1          /* enable loopback delivery */
#define LWIP_HAVE_LOOPIF            1          /* a loopback interface at ::1 (its own ip_input path);
                                               * lets the PC test drive a real lwIP TCP round-trip over ::1 */

/* Keep it small: no stats, minimal asserts. */
#define LWIP_STATS                  0
#define LWIP_ERRNO_STDINCLUDE       1

#endif /* CP_LWIPOPTS_H */
