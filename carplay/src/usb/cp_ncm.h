/*
 * CDC-NCM framing (NTB-16). After authentication, CarPlay runs over an IP network tunnelled through
 * USB: the iPhone exposes an "Apple USB Ethernet" (NCM) interface (seen in config 6), and Ethernet
 * frames are carried inside NCM Transfer Blocks over its bulk pipes. This module wraps/unwraps those
 * blocks and sends/receives one frame at a time over a pluggable transport.
 *
 * An IP stack (lwIP) binds on top of this as a network interface — that, and AirPlay above it, come
 * next. NTB fields are little-endian (USB). Our own code, from the public CDC-NCM 1.0 format.
 */
#ifndef CP_NCM_H
#define CP_NCM_H

#include <stddef.h>
#include <stdint.h>

struct cp_ncm_io {
    int (*write)(void *ctx, const uint8_t *buf, size_t len);     /* 0 ok, 1 = nothing of it arrived, send it again in another shape */
    int (*read)(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms); /* >0/0/<0 */
    void *ctx;
};

struct cp_ncm_dgram { const uint8_t *data; size_t len; };

/* Wrap one Ethernet frame into an NTB-16. Returns the NTB length, or 0 if it does not fit. */
size_t cp_ncm_wrap(uint8_t *out, size_t cap, uint16_t seq, const uint8_t *frame, size_t flen);

/* The same with the frame at another place, for try 1, 2 ...: zeros in front of it, or put so that it lies across two USB packets. */
size_t cp_ncm_wrap_try(uint8_t *out, size_t cap, uint16_t seq, const uint8_t *frame, size_t flen, unsigned k);

/* Parse an NTB-16, filling up to maxd datagrams that point into ntb. Returns the count, or -1 if
 * the block is malformed. */
int cp_ncm_unwrap(const uint8_t *ntb, size_t len, struct cp_ncm_dgram *out, int maxd);

struct cp_ncm;

struct cp_ncm *cp_ncm_open(const struct cp_ncm_io *io);
int cp_ncm_send_frame(struct cp_ncm *n, const uint8_t *frame, size_t len);              /* 0 ok */
int cp_ncm_recv_frame(struct cp_ncm *n, uint8_t *buf, size_t maxlen, int timeout_ms);   /* >0/0/<0 */
void cp_ncm_close(struct cp_ncm *n);

#endif /* CP_NCM_H */
