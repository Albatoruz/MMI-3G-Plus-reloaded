/* NCM bulk-pipe adapter (QNX libusbdi). See cp_usb_ncm.h. Our own code. */
#include "cp_usb_ncm.h"
#include "cp_usb_rx.h"
#include "../cp_note.h"

#include <stdlib.h>
#include <string.h>
#include <sys/usbdi.h>

struct cp_usb_ncm { struct usbd_device *dev, *ctl; struct usbd_pipe *in, *out, *note; struct cp_usb_tx *tx; struct cp_usb_rx *rx; };

static int ncm_write(void *ctx, const uint8_t *buf, size_t len) { return cp_usb_tx_write(((struct cp_usb_ncm *)ctx)->tx, buf, len, 400); }     /* 338 of 343 freed ones went within five tries; then the frame is dropped: TCP sends it again, and nobody waits 10 s for it */
static int ncm_read(void *ctx, uint8_t *buf, size_t max, int ms) { return cp_usb_rx_read(((struct cp_usb_ncm *)ctx)->rx, buf, max, ms); }

/* One NCM class request (endpoint 0: the library waits for the answer) to the control interface. Bytes moved, or -1. */
static int ncm_class(struct usbd_device *dev, int in, int request, int iface, unsigned char *data, int len)
{
    struct usbd_desc_node *node = 0;
    usbd_device_descriptor_t *dd = usbd_device_descriptor(dev, &node);
    struct usbd_pipe *p = 0;
    struct usbd_urb *urb = usbd_alloc_urb(0);
    unsigned char *b = usbd_alloc(64);
    _uint32 st = 0, got = 0;
    int rc = -1;
    if (urb && b && len <= 64 && dd && usbd_open_pipe(dev, (usbd_descriptors_t *)dd, &p) == 0) {
        memcpy(b, data, (size_t)len);
        usbd_setup_vendor(urb, in ? URB_DIR_IN | URB_SHORT_XFER_OK : URB_DIR_OUT, (_uint16)request, 0x20 | USB_RECIPIENT_INTERFACE,
                          0, (_uint16)iface, b, (_uint32)len);
        if (usbd_io(urb, p, 0, 0, 2000) == 0) {
            usbd_urb_status(urb, &st, &got);
            if (in) memcpy(data, b, got < (_uint32)len ? got : (_uint32)len);
            rc = (int)got;
        }
        usbd_close_pipe(p);
    }
    if (b) usbd_free(b);
    if (urb) usbd_free_urb(urb);
    return rc;
}

/* The phone says on its notice channel that the network is connected and how fast it is (public CDC notices 0x00 and 0x2A). Until both have
 * been READ it takes no data at all (the BMW project's finding; test7 in a car: every packet stood from the first one on). The reading must
 * be open before the data setting is chosen. No word: the setting is chosen once more, then we try anyway. */
static int wait_ready(struct cp_usb_ncm *m, const struct cp_usb_result *res, struct cp_usb_notes *n, int ms)
{
    uint8_t b[64]; int con = 0, count = 0, got, left = ms; unsigned long down = 0, up = 0;
    while (left > 0) {
        got = cp_usb_notes_next(n, b, sizeof b, 200);
        if (got < 0) break;
        if (!got) { left -= 200; if (left == ms / 2 / 200 * 200 && !count) { cp_note("NCM: no notice yet, choosing the data setting again");
            usbd_select_interface(m->dev, (_uint8)res->net_data, 0); usbd_select_interface(m->dev, (_uint8)res->net_data, (_uint8)res->net_alt); } continue; }
        if (++count > 50) break;
        if (got >= 8 && b[1] == 0x00) con = b[2] | b[3] << 8;
        else if (got >= 16 && b[1] == 0x2a) { down = b[8] | b[9] << 8 | (unsigned long)b[10] << 16 | (unsigned long)b[11] << 24; up = b[12] | b[13] << 8 | (unsigned long)b[14] << 16 | (unsigned long)b[15] << 24; }
        cp_note("NCM: notice %d, kind %02x, %d bytes: connected %d, speed %lu/%lu", count, b[1], got, con, down, up);
        if (con && down && up) { cp_note("NCM: the iPhone says its network is ready"); return 1; }
    }
    cp_note("NCM: the iPhone did NOT say its network is ready (%d notices), trying anyway", count);
    return 0;
}

struct cp_usb_ncm *cp_usb_open_ncm(struct cp_usb *u, const struct cp_usb_result *res, struct cp_ncm_io *io)
{
    struct cp_usb_ncm *m; struct cp_usb_notes *notes = 0; int a = -1, b = -1, n;
    if (!u || !res || !io || res->net_iface < 0) return NULL;
    if (!res->net_in[0] || !res->net_out[0]) { cp_note("NCM: the iPhone's description lists no channels for interface %d", res->net_iface); return NULL; }
    {   /* what the phone wants (public NCM requests), then the block size we take */
        unsigned char q[28] = { 0 }, sz[4] = { 0, 0x40, 0, 0 };          /* 16384 */
        n = ncm_class(cp_usb_device(u), 1, 0x80, res->net_iface, q, 28);
        cp_note("NCM: phone's settings: %d bytes, in max %u, out max %u, out divisor/remainder/alignment %u/%u/%u", n,
               q[4] | q[5] << 8 | q[6] << 16 | (unsigned)q[7] << 24, q[16] | q[17] << 8 | q[18] << 16 | (unsigned)q[19] << 24,
               q[20] | q[21] << 8, q[22] | q[23] << 8, q[24] | q[25] << 8);
        cp_note("NCM: block size set: %s", ncm_class(cp_usb_device(u), 0, 0x86, res->net_iface, sz, 4) < 0 ? "refused" : "ok");
    }
    if (!(m = calloc(1, sizeof *m))) return NULL;
    if (!(m->dev = cp_usb_attach_iface(u, res->configuration, res->net_data))) { free(m); return NULL; }
    if (res->net_note[0] && (m->ctl = cp_usb_attach_iface(u, res->configuration, res->net_iface)) != 0
        && (a = usbd_open_pipe(m->ctl, (usbd_descriptors_t *)res->net_note, &m->note)) == 0) notes = cp_usb_notes_start(m->note, (size_t)(res->net_note[4] | res->net_note[5] << 8));
    cp_note("NCM: notice channel %02x: %s", res->net_note[2], notes ? "reading" : res->net_note[0] ? "NOT opened" : "none"); a = -1;
    n = usbd_select_interface(m->dev, (_uint8)res->net_data, (_uint8)res->net_alt);      /* only this setting carries data */
    if (n) cp_note("NCM: interface %d setting %d not taken, code %d", res->net_data, res->net_alt, n);
    if (!n && notes) wait_ready(m, res, notes, 6000);
    cp_usb_notes_stop(notes);
    if (n || (a = usbd_open_pipe(m->dev, (usbd_descriptors_t *)res->net_in, &m->in)) != 0 || (b = usbd_open_pipe(m->dev, (usbd_descriptors_t *)res->net_out, &m->out)) != 0
        || !(m->tx = cp_usb_tx_start(m->out, res->net_out[2], "network", 16384)) || !(m->rx = cp_usb_rx_start(m->in))) {
        cp_note("NCM: channels not opened (in %d, out %d, sending %s)", a, b, m->tx ? "ok" : "no memory");
        cp_usb_close_ncm(m);
        return NULL;
    }
    io->write = ncm_write; io->read = ncm_read; io->ctx = m;
    return m;
}

void cp_usb_close_ncm(struct cp_usb_ncm *m)
{
    if (!m) return;
    cp_usb_rx_stop(m->rx); cp_usb_tx_stop(m->tx);
    if (m->in) usbd_close_pipe(m->in);
    if (m->out) usbd_close_pipe(m->out);
    if (m->note) usbd_close_pipe(m->note);
    cp_usb_detach(m->ctl); cp_usb_detach(m->dev); free(m);
}
