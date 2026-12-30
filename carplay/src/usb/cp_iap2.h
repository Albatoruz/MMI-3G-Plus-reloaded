/*
 * iAP2 link layer. This is Apple's accessory protocol; it runs as a byte stream inside the CarKit
 * channel (cp_carkit). This module does the link framing only: the start-of-packet marker, the
 * length, the control byte (SYN/ACK/...), per-packet checksums, link synchronisation (we send a
 * SYN describing our sessions, the device answers SYN+ACK, we ACK), and sending/receiving payloads
 * on a session. The iAP2 *messages* that ride on top — identification and the MFi authentication
 * challenge/response (which uses src/mfi/) — are a layer above this and come next.
 *
 * Our own code, from the public iAP2 link description. The exact sequence/ack mechanics and some
 * field values are only confirmed against a real iPhone on the car; the PC test here uses a fake
 * device that frames packets the same way, so it proves our encoder/decoder and the handshake
 * state machine are self-consistent, not the byte layout against Apple.
 */
#ifndef CP_IAP2_H
#define CP_IAP2_H

#include <stddef.h>
#include <stdint.h>

/* Byte transport under the link layer (satisfied by cp_carkit, or the fake). write returns 0 on
 * success; read returns >0 bytes, 0 on timeout, <0 on error. */
struct cp_iap2_io {
    int (*write)(void *ctx, const uint8_t *buf, size_t len);
    int (*read)(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms);
    void *ctx;
};

/* Session ids we announce in our SYN (arbitrary, must be consistent within a link). */
enum { CP_IAP2_CONTROL_SESSION = 0x0A, CP_IAP2_EA_SESSION = 0x0B };

struct cp_iap2;

/* Runs link synchronisation. NULL on failure. */
struct cp_iap2 *cp_iap2_open(const struct cp_iap2_io *io, int timeout_ms);

/* Send one payload on a session as a link data packet. 0 ok, -1 error. */
int cp_iap2_send(struct cp_iap2 *h, uint8_t session, const uint8_t *payload, size_t len);

/* Receive one data packet's payload into buf; sets *session. Returns payload length, 0 on timeout,
 * <0 on error. Pure link ACKs are consumed internally. */
int cp_iap2_recv(struct cp_iap2 *h, uint8_t *session, uint8_t *buf, size_t maxlen, int timeout_ms);

void cp_iap2_close(struct cp_iap2 *h);

#endif /* CP_IAP2_H */
