/* usbmux bulk-pipe adapter (QNX libusbdi). See cp_usb_mux.h. Our own code. */
#include "cp_usb_mux.h"
#include "cp_usb_rx.h"
#include "../cp_note.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/usbdi.h>

#define BOUNCE 65536          /* DMA-safe bounce buffer; >= one usbmux MTU */

struct cp_usb_mux {
    struct usbd_pipe *in, *out;
    struct usbd_urb *out_urb;
    unsigned char *outbuf;
    struct cp_usb_rx *rx;
};

/* cp_mux_io.write: send all len bytes on the bulk OUT pipe. 0 on success, -1 on error. */
static int mux_write(void *ctx, const uint8_t *buf, size_t len)
{
    struct cp_usb_mux *m = ctx;
    size_t off = 0;
    while (off < len) {
        _uint32 st = 0, got = 0;
        size_t n = len - off;
        int rc; time_t t0;
        if (n > BOUNCE) n = BOUNCE;
        memcpy(m->outbuf, buf + off, n);
        usbd_setup_bulk(m->out_urb, URB_DIR_OUT, m->outbuf, (_uint32)n);
        /* Bulk OUT to the iPhone can NAK for many seconds on this MMI (observed 0.5-45 s by
         * on-car testing); a short timeout would drop a frame and break the mux stream. */
        t0 = time(0);
        rc = usbd_io(m->out_urb, m->out, 0, 0, 45000);
        usbd_urb_status(m->out_urb, &st, &got);
        if (time(0) - t0 > 2 || rc != 0 || got != n) { static int said; if (said++ < 40) cp_note("USB usbmux: sending %u bytes took %ld s, code %d, status %x, %u sent", (unsigned)n, (long)(time(0) - t0), rc, (unsigned)st, (unsigned)got); }
        if (rc != 0 || got != n) return -1;
        off += n;
    }
    return 0;
}

static int mux_read(void *ctx, uint8_t *buf, size_t max, int timeout_ms)
{ return cp_usb_rx_read(((struct cp_usb_mux *)ctx)->rx, buf, max, timeout_ms); }

struct cp_usb_mux *cp_usb_open_usbmux(struct cp_usb *u, const struct cp_usb_result *res, struct cp_mux_io *io)
{
    struct usbd_device *dev = cp_usb_device(u);
    usbd_interface_descriptor_t *id;
    usbd_endpoint_descriptor_t *in_ed = 0, *out_ed = 0;
    struct usbd_desc_node *node = 0;
    struct cp_usb_mux *m;
    int ep, cfg, iface;

    if (!dev || !res || res->usbmux_iface < 0 || !io) return NULL;
    cfg = res->configuration;
    iface = res->usbmux_iface;

    usbd_select_interface(dev, (_uint8)iface, 0);
    id = usbd_interface_descriptor(dev, (_uint8)cfg, (_uint8)iface, 0, &node);
    if (!id) return NULL;

    for (ep = 0; ep < id->bNumEndpoints; ep++) {
        struct usbd_desc_node *en = 0;
        usbd_endpoint_descriptor_t *ed = usbd_endpoint_descriptor(dev, (_uint8)cfg, (_uint8)iface, 0, (_uint8)ep, &en);
        if (!ed || (ed->bmAttributes & 0x03) != 0x02) continue;   /* bulk only */
        if (ed->bEndpointAddress & 0x80) in_ed = ed; else out_ed = ed;
    }
    if (!in_ed || !out_ed) return NULL;

    m = calloc(1, sizeof *m);
    if (!m) return NULL;
    m->outbuf = usbd_alloc(BOUNCE);
    m->out_urb = usbd_alloc_urb(0);
    if (!m->outbuf || !m->out_urb ||
        usbd_open_pipe(dev, (usbd_descriptors_t *)in_ed, &m->in) != 0 ||
        usbd_open_pipe(dev, (usbd_descriptors_t *)out_ed, &m->out) != 0 ||
        !(m->rx = cp_usb_rx_start(m->in))) {
        cp_usb_close_usbmux(m);
        return NULL;
    }
    io->write = mux_write;
    io->read = mux_read;
    io->ctx = m;
    return m;
}

void cp_usb_close_usbmux(struct cp_usb_mux *m)
{
    if (!m) return;
    cp_usb_rx_stop(m->rx);
    if (m->in) usbd_close_pipe(m->in);
    if (m->out) usbd_close_pipe(m->out);
    if (m->out_urb) usbd_free_urb(m->out_urb);
    if (m->outbuf) usbd_free(m->outbuf);
    free(m);
}
