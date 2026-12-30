/* A thread that always has a read waiting on one bulk IN pipe and queues what arrives. Without it every
 * short poll would start and abort a transfer, which loses data and costs up to a second. Our own code. */
#ifndef CP_USB_RX_H
#define CP_USB_RX_H
#include <stddef.h>
#include <stdint.h>
struct usbd_pipe; struct cp_usb_rx;
struct cp_usb_rx *cp_usb_rx_start(struct usbd_pipe *in);
int cp_usb_rx_read(struct cp_usb_rx *r, uint8_t *buf, size_t max, int timeout_ms);  /* bytes, 0 = nothing in time, -1 = pipe dead */
void cp_usb_rx_stop(struct cp_usb_rx *r);   /* before the pipe is closed; r may be NULL */
#endif
