/* AirPlay pairing, the car's side: POST /pair-setup (first meeting, fixed code), /pair-verify (every connection, gives the session key)
 * and /auth-setup (the car proves its Apple identity). Own code; message layout from HomeKit's published protocol and facts seen in
 * bmw-cic-mmi (docs/CARPLAY.md). Phones are remembered in memory, and in a file if a path is given. */
#ifndef CP_APPAIR_H
#define CP_APPAIR_H
#include "cp_apcrypto.h"
struct cp_mfi;
#define AP_PHONES 4
struct ap_phone { char id[64]; uint8_t key[32]; };
struct ap_pair {
    uint8_t seed[32], pub[32]; char id[40], device[20], pub_hex[65];         /* who we are */
    struct ap_phone phone[AP_PHONES]; int nphone;
    const char *file; struct cp_mfi *mfi;
    /* one connection */
    int step, vstep, verified, proven; struct ap_srp srp; uint8_t es[32], ep[32], peer[32], shared[32];
    const char *why;                                                        /* the last refusal, for the log */
};
int  ap_pair_init(struct ap_pair *p, const char *file, struct cp_mfi *mfi);       /* makes or loads the identity */
void ap_pair_connection(struct ap_pair *p);                                       /* a new connection begins */
int  ap_pair_setup(struct ap_pair *p, const uint8_t *in, size_t n, struct ap_tlv *out);    /* always answers; refusals are inside */
int  ap_pair_verify(struct ap_pair *p, const uint8_t *in, size_t n, struct ap_tlv *out);   /* p->verified: from the next byte on everything is encrypted with p->shared */
int  ap_auth_setup(struct ap_pair *p, const uint8_t *in, size_t n, uint8_t *out, size_t cap);   /* length or -1 */
#endif
