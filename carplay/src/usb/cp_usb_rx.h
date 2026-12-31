/* Bulk transfers on QNX's io-usb, for the usbmux and the network link. Own code.
 * On this MMI usbd_io() on a bulk pipe only STARTS a transfer: it returns at once, the result is there when the callback has run
 * (Android Auto found that in a car; the library shows it too: only endpoint 0 waits). Never read the result without waiting.
 * Receiving: a thread always has one transfer open, without a time limit, so nothing is lost between two reads. */
#ifndef CP_USB_RX_H
#define CP_USB_RX_H
#include <stddef.h>
#include <stdint.h>
struct usbd_pipe;
struct cp_usb_rx; struct cp_usb_tx;
struct cp_usb_rx *cp_usb_rx_start(struct usbd_pipe *in);
int cp_usb_rx_read(struct cp_usb_rx *r, uint8_t *buf, size_t max, int timeout_ms);      /* bytes, 0 = nothing came in time, -1 = link gone */
void cp_usb_rx_stop(struct cp_usb_rx *r);
struct cp_usb_tx *cp_usb_tx_start(struct usbd_pipe *out, int ep, const char *name, size_t most);      /* most = largest transfer */
int cp_usb_tx_write(struct cp_usb_tx *t, const uint8_t *buf, size_t len, int timeout_ms);       /* 0 = all sent, -1 = failed, 1 = nothing of it arrived, the channel was reset: send it again, best in another shape (timeout_ms counts on) */
void cp_usb_tx_report(struct cp_usb_tx *t);       /* how long the sizes took, into the log */
void cp_usb_tx_stop(struct cp_usb_tx *t);
/* The network's notices (a small interrupt channel). One is asked for at a time. */
struct cp_usb_notes;
struct cp_usb_notes *cp_usb_notes_start(struct usbd_pipe *p, size_t packet);            /* asks for the first one */
int cp_usb_notes_next(struct cp_usb_notes *n, uint8_t *buf, size_t max, int timeout_ms);       /* bytes; 0 = none in time, still waiting; -1 = failed */
void cp_usb_notes_stop(struct cp_usb_notes *n);
/* What the USB chip itself is doing, into the log; only reads (cp_ehci_look_qnx.c). */
void cp_ehci_look(const char *why);
/* The transfer that stands on sending channel ep: 1 = the phone answers nothing to its data (transmission errors all the time; its answers to the
 * chip's small "ready?" question may still come), 0 = anything else (busy, moving, not known). *left = bytes not taken yet. Only reads. */
int cp_ehci_deaf(int ep, unsigned *left);
#endif
