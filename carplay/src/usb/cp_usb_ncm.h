/*
 * The NCM bulk-pipe adapter: the bridge from the USB bring-up (cp_usb.*) to the network layer
 * (cp_ncm -> IP). After the CarPlay switch the iPhone exposes a CDC-NCM "Apple USB Ethernet"
 * interface; this finds its data interface's bulk IN/OUT endpoints and exposes them as a
 * cp_ncm_io, so cp_ncm (and, above it, an IP stack and AirPlay) can run over the real pipes.
 *
 * QNX / libusbdi only, like cp_usb_mux: built for the MMI, exercised on the car, no PC stand-in.
 */
#ifndef CP_USB_NCM_H
#define CP_USB_NCM_H

#include "cp_usb.h"
#include "cp_ncm.h"

struct cp_usb_ncm;

/* Opens the NCM data interface's bulk IN/OUT pipes on the attached device and fills *io to drive
 * cp_ncm over them. NULL on failure. */
struct cp_usb_ncm *cp_usb_open_ncm(struct cp_usb *u, const struct cp_usb_result *res, struct cp_ncm_io *io);

void cp_usb_close_ncm(struct cp_usb_ncm *m);

#endif /* CP_USB_NCM_H */
