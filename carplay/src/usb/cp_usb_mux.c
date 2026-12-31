/* usbmux bulk-pipe adapter (QNX libusbdi). See cp_usb_mux.h. Our own code. */
#include "cp_usb_mux.h"
#include "cp_usb_rx.h"
#include "../cp_note.h"

#include <stdlib.h>
#include <sys/usbdi.h>

struct cp_usb_mux { struct usbd_device *dev; struct usbd_pipe *in, *out; struct cp_usb_tx *tx; struct cp_usb_rx *rx; };

/* Sending to the iPhone can stand for many seconds on this MMI (0.5 to 45 s were seen in a car); giving up early would lose a piece
 * and break the whole stream. */
static int mux_write(void *ctx, const uint8_t *buf, size_t len) { return cp_usb_tx_write(((struct cp_usb_mux *)ctx)->tx, buf, len, 45000); }
static int mux_read(void *ctx, uint8_t *buf, size_t max, int ms) { return cp_usb_rx_read(((struct cp_usb_mux *)ctx)->rx, buf, max, ms); }

struct cp_usb_mux *cp_usb_open_usbmux(struct cp_usb *u, const struct cp_usb_result *res, struct cp_mux_io *io)
{
    struct cp_usb_mux *m; int a = -1, b = -1;
    if (!u || !res || !io || res->usbmux_iface < 0) return NULL;
    if (!res->mux_in[0] || !res->mux_out[0]) { cp_note("usbmux: the iPhone's description lists no channels for it"); return NULL; }
    if (!(m = calloc(1, sizeof *m))) return NULL;
    m->dev = cp_usb_device(u);          /* the first handle with the interface selected: worked in a tester's car */
    { int rc = usbd_select_interface(m->dev, (_uint8)res->usbmux_iface, 0); if (rc) cp_note("usbmux: interface %d not taken, code %d", res->usbmux_iface, rc); }
    if ((a = usbd_open_pipe(m->dev, (usbd_descriptors_t *)res->mux_in, &m->in)) != 0 || (b = usbd_open_pipe(m->dev, (usbd_descriptors_t *)res->mux_out, &m->out)) != 0
        || !(m->tx = cp_usb_tx_start(m->out, res->mux_out[2], "usbmux", 16384)) || !(m->rx = cp_usb_rx_start(m->in))) {
        cp_note("usbmux: channels not opened (in %d, out %d, sending %s)", a, b, m->tx ? "ok" : "no memory");
        cp_usb_close_usbmux(m);
        return NULL;
    }
    io->write = mux_write; io->read = mux_read; io->ctx = m;
    return m;
}

void cp_usb_close_usbmux(struct cp_usb_mux *m)
{
    if (!m) return;
    cp_usb_rx_stop(m->rx); cp_usb_tx_stop(m->tx);
    if (m->in) usbd_close_pipe(m->in);
    if (m->out) usbd_close_pipe(m->out);
    free(m);
}
