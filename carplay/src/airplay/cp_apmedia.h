/* The channels beside AirPlay's control connection, over lwIP, all driven by its callbacks (one thread):
 *   event   TCP, encrypted: we send commands to the phone (key picture wanted, knob)
 *   timing  UDP: clock questions both ways
 *   screen  TCP: the picture. 128-byte header (length, kind, time), body: kind 1 = H.264 parameter sets (avcC), kind 0 = one encrypted picture
 *   sound   UDP: taken and dropped for now
 * Pictures come out as Annex B, parameter sets as a piece of their own. Own code; layouts are facts seen in bmw-cic-mmi. */
#ifndef CP_APMEDIA_H
#define CP_APMEDIA_H
#include <stdint.h>
#include "cp_airplay.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
struct ap_media {
    struct ap_channels ch; struct ap_pair *pair;
    void (*video)(void *ctx, const uint8_t *annexb, int n, int is_config); void *vctx;
    void (*log)(const char *line);
    ip_addr_t phone;                                      /* set when the control connection comes */
    struct tcp_pcb *ev_l, *ev, *sc_l, *sc; struct udp_pcb *time, *keep, *snd[4][2]; int snd_type[4]; int phone_time; uint32_t asked;
    uint8_t ev_key[32], sc_key[32]; uint64_t ev_n, sc_n; int cseq;
    uint8_t head[128], *body; unsigned hn, bn, blen, cap; int sc_bad;
    unsigned long pictures, configs, picture_bytes, sound_packets, bad; uint32_t first_ms, last_ms;
};
void ap_media_init(struct ap_media *m, struct ap_pair *pair, void (*video)(void *, const uint8_t *, int, int), void *vctx, void (*log)(const char *));
void ap_media_tick(struct ap_media *m);                   /* now and then: clock questions */
int  ap_media_key(struct ap_media *m);                    /* asks the phone for a key picture; 0 = sent */
int  ap_media_knob(struct ap_media *m, int press, int home, int back, int x, int y, int turn);
int  ap_media_knob_pair(struct ap_media *m, int press, int home, int back, int x, int y, int turn);  /* movement + release, one TCP output */
int ap_media_open(struct ap_media *m, const char *url);     /* "maps:", "mobilephone:", "music:" */
int ap_media_siri(struct ap_media *m);
#endif
