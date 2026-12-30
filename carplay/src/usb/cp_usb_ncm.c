/* NCM bulk-pipe adapter (QNX libusbdi). See cp_usb_ncm.h. Our own code. */
#include "cp_usb_ncm.h"
#include "cp_usb_rx.h"
#include "../cp_note.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/usbdi.h>

#define BOUNCE 16384          /* DMA-safe bounce buffer; >= one NTB */
#define CDC_DATA_CLASS 0x0A   /* the NCM data interface carries the bulk endpoints */
#define MAX_IFACE 16
#define MAX_ALT 8

struct cp_usb_ncm {
    struct usbd_pipe *in, *out;
    struct usbd_urb *out_urb;
    unsigned char *outbuf;
    struct cp_usb_rx *rx;
};

static int ncm_write(void *ctx, const uint8_t *buf, size_t len)
{
    struct cp_usb_ncm *m = ctx;
    size_t off = 0;
    while (off < len) {
        _uint32 st = 0, got = 0;
        size_t n = len - off;
        int rc; time_t t0;
        if (n > BOUNCE) n = BOUNCE;
        memcpy(m->outbuf, buf + off, n);
        usbd_setup_bulk(m->out_urb, URB_DIR_OUT, m->outbuf, (_uint32)n);
        t0 = time(0);
        rc = usbd_io(m->out_urb, m->out, 0, 0, 10000);
        usbd_urb_status(m->out_urb, &st, &got);
        if (time(0) - t0 > 2 || rc != 0 || got != n) { static int said; if (said++ < 40) cp_note("USB network: sending %u bytes took %ld s, code %d, status %x, %u sent", (unsigned)n, (long)(time(0) - t0), rc, (unsigned)st, (unsigned)got); }
        if (rc != 0 || got != n) return -1;
        off += n;
    }
    return 0;
}

static int ncm_read(void *ctx, uint8_t *buf, size_t max, int timeout_ms)
{ return cp_usb_rx_read(((struct cp_usb_ncm *)ctx)->rx, buf, max, timeout_ms); }

/* One NCM class request to the control interface. Bytes moved, or -1. */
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

/* Finds the CDC-Data interface and alt setting that has two bulk endpoints. Returns 1 and sets
 * iface, alt and the endpoint descriptors; 0 if not found. */
static int find_data_iface(struct usbd_device *dev, int cfg, int *iface, int *alt,
                           usbd_endpoint_descriptor_t **in_ed, usbd_endpoint_descriptor_t **out_ed)
{
    int i, a, ep;
    for (i = 0; i < MAX_IFACE; i++) {
        for (a = 0; a < MAX_ALT; a++) {
            struct usbd_desc_node *node = 0;
            usbd_interface_descriptor_t *id = usbd_interface_descriptor(dev, (_uint8)cfg, (_uint8)i, (_uint8)a, &node);
            usbd_endpoint_descriptor_t *ine = 0, *oute = 0;
            if (!id) continue;
            if (id->bInterfaceClass != CDC_DATA_CLASS || id->bNumEndpoints < 2) continue;
            for (ep = 0; ep < id->bNumEndpoints; ep++) {
                struct usbd_desc_node *en = 0;
                usbd_endpoint_descriptor_t *ed = usbd_endpoint_descriptor(dev, (_uint8)cfg, (_uint8)i, (_uint8)a, (_uint8)ep, &en);
                if (!ed || (ed->bmAttributes & 0x03) != 0x02) continue;   /* bulk only */
                if (ed->bEndpointAddress & 0x80) ine = ed; else oute = ed;
            }
            if (ine && oute) { *iface = i; *alt = a; *in_ed = ine; *out_ed = oute; return 1; }
        }
    }
    return 0;
}

struct cp_usb_ncm *cp_usb_open_ncm(struct cp_usb *u, const struct cp_usb_result *res, struct cp_ncm_io *io)
{
    struct usbd_device *dev = cp_usb_device(u);
    usbd_endpoint_descriptor_t *in_ed = 0, *out_ed = 0;
    struct cp_usb_ncm *m;
    int cfg, iface = -1, alt = -1;

    if (!dev || !res || !io) return NULL;
    cfg = res->configuration;
    if (!find_data_iface(dev, cfg, &iface, &alt, &in_ed, &out_ed)) return NULL;

    if (res->net_iface >= 0) {          /* what the phone wants (public NCM requests), then the block size we take */
        unsigned char q[28] = { 0 }, sz[4] = { 0, 0x40, 0, 0 };          /* 16384 */
        int n = ncm_class(dev, 1, 0x80, res->net_iface, q, 28);
        printf("NCM: phone's settings: %d bytes, in max %u, out max %u, out divisor/remainder/alignment %u/%u/%u\n", n,
               q[4] | q[5] << 8 | q[6] << 16 | (unsigned)q[7] << 24, q[16] | q[17] << 8 | q[18] << 16 | (unsigned)q[19] << 24,
               q[20] | q[21] << 8, q[22] | q[23] << 8, q[24] | q[25] << 8);
        printf("NCM: block size set: %s\n", ncm_class(dev, 0, 0x86, res->net_iface, sz, 4) < 0 ? "refused" : "ok");
    }
    usbd_select_interface(dev, (_uint8)iface, (_uint8)alt);   /* alt 1 carries the bulk endpoints */

    m = calloc(1, sizeof *m);
    if (!m) return NULL;
    m->outbuf = usbd_alloc(BOUNCE);
    m->out_urb = usbd_alloc_urb(0);
    if (!m->outbuf || !m->out_urb ||
        usbd_open_pipe(dev, (usbd_descriptors_t *)in_ed, &m->in) != 0 ||
        usbd_open_pipe(dev, (usbd_descriptors_t *)out_ed, &m->out) != 0 ||
        !(m->rx = cp_usb_rx_start(m->in))) {
        cp_usb_close_ncm(m);
        return NULL;
    }
    io->write = ncm_write;
    io->read = ncm_read;
    io->ctx = m;
    return m;
}

void cp_usb_close_ncm(struct cp_usb_ncm *m)
{
    if (!m) return;
    cp_usb_rx_stop(m->rx);
    if (m->in) usbd_close_pipe(m->in);
    if (m->out) usbd_close_pipe(m->out);
    if (m->out_urb) usbd_free_urb(m->out_urb);
    if (m->outbuf) usbd_free(m->outbuf);
    free(m);
}
