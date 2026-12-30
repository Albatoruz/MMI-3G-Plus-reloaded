/*
 * The usbmux bulk-pipe adapter: the bridge from the USB bring-up (cp_usb.*) to the protocol
 * layers (cp_mux -> lockdown -> TLS). After cp_usb_bring_up reaches CP_USB_CARPLAY_READY, this
 * opens the two bulk endpoints of the phone's usbmux interface and exposes them as a cp_mux_io
 * (read/write), so cp_mux_open can run the multiplexer over the real USB pipes.
 *
 * QNX / libusbdi only (it talks to the real USB stack); there is no PC stand-in, so it is built
 * for the MMI and exercised on the car, not on the PC.
 */
#ifndef CP_USB_MUX_H
#define CP_USB_MUX_H

#include "cp_usb.h"
#include "cp_mux.h"

struct cp_usb_mux;

/* Opens the usbmux interface's bulk IN/OUT pipes on the attached device and fills *io to drive
 * cp_mux over them. NULL on failure. */
struct cp_usb_mux *cp_usb_open_usbmux(struct cp_usb *u, const struct cp_usb_result *res, struct cp_mux_io *io);

void cp_usb_close_usbmux(struct cp_usb_mux *m);

#endif /* CP_USB_MUX_H */
