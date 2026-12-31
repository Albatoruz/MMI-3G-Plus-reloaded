/*
 * usbmux: Apple's multiplexer that carries TCP-like connections over the iPhone's usbmux USB
 * interface (ff/fe/02), which appears after the CarPlay role switch (see cp_usb.h). The
 * iPhone's services sit on ports reached through it; lockdown ("Trust this computer", then
 * starting the other services) is on port 62078.
 *
 * On the wire (facts confirmed against bmw-cic-mmi and usbmuxd; the code here is our own):
 *   mux header: u32 protocol (big-endian), u32 total length (whole packet).
 *   from version 2, non-version packets add: u32 magic 0xfeedface, u16 tx_seq, u16 rx_seq.
 *   protocols: 0 version, 1 control, 2 setup, 6 TCP. TCP packets carry a 20-byte TCP header
 *   (ports, seq, ack, flags SYN/ACK/RST, window scaled by 8) and behave like a small TCP.
 *
 * This layer is transport-agnostic: the caller supplies read/write over the usbmux bulk pipes
 * (QNX libusbdi on the MMI; an in-memory fake for the PC test), so the protocol logic is
 * testable off the car.
 */
#ifndef CP_MUX_H
#define CP_MUX_H

#include <stddef.h>
#include <stdint.h>

#define CP_MUX_LOCKDOWN_PORT 62078

/* The bulk transport. write sends one buffer (0 on success; 1 = nothing of it arrived, send it again, best in another shape). read returns bytes read, 0 on
 * timeout, <0 on error. */
struct cp_mux_io {
    int (*write)(void *ctx, const uint8_t *buf, size_t len);
    int (*read)(void *ctx, uint8_t *buf, size_t maxlen, int timeout_ms);
    void *ctx;
};

struct cp_mux;
struct cp_mux_conn;

/* Opens the multiplexer: version handshake, then (for version 2) the setup packet. NULL on
 * failure. */
struct cp_mux *cp_mux_open(const struct cp_mux_io *io, int timeout_ms);
int cp_mux_version(const struct cp_mux *m);

/* Opens a TCP connection to a device port (the TCP three-way handshake). NULL if refused. */
struct cp_mux_conn *cp_mux_connect(struct cp_mux *m, uint16_t port, int timeout_ms);

/* Sends/receives bytes on a connection. recv returns bytes (>0), 0 on timeout, <0 if closed. */
int cp_mux_send(struct cp_mux_conn *c, const uint8_t *buf, size_t len);
int cp_mux_recv(struct cp_mux_conn *c, uint8_t *buf, size_t maxlen, int timeout_ms);

void cp_mux_close(struct cp_mux_conn *c);
void cp_mux_free(struct cp_mux *m);

#endif /* CP_MUX_H */
