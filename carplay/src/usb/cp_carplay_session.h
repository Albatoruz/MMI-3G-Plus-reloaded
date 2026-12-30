/*
 * CarPlay session start over iAP2: the step between authentication and AirPlay.
 *
 * The iPhone reports CarPlayAvailability (0x4300); we answer each one with CarPlayStartSession (0x4301),
 * which tells it where our AirPlay receiver is. So the network link must be up and the receiver listening
 * BEFORE this runs. Message ids and fields: facts seen in bmw-cic-mmi (used in cars); own code.
 */
#ifndef CP_CARPLAY_SESSION_H
#define CP_CARPLAY_SESSION_H

#include <stddef.h>
#include <stdint.h>

struct cp_iap2;

struct cp_carplay_target {
    const char *ip6;             /* our IPv6 link-local address as text; required */
    uint32_t port;               /* AirPlay port; required */
    const char *device_id;       /* "AA:BB:.." as in /info; NULL: left out */
    const char *public_key_hex;  /* the receiver's Ed25519 key; NULL: left out (NOT BUILT YET: AirPlay pairing) */
    const char *source_version;  /* AirPlay version as in /info; NULL: left out */
};

/* Reports each control message from the iPhone: id and length only. NULL to disable. */
typedef void (*cp_cp_trace)(void *tctx, uint16_t msg_id, size_t len);

/* 0 = sent after CarPlayAvailability; 1 = none came within timeout_ms, sent anyway; <0 = error. */
int cp_carplay_start(struct cp_iap2 *link, const struct cp_carplay_target *t,
                     cp_cp_trace trace, void *tctx, int timeout_ms);

/* Sends it once more (when no AirPlay connection follows). 0 / -1. */
int cp_carplay_resend(struct cp_iap2 *link, const struct cp_carplay_target *t);

#endif
