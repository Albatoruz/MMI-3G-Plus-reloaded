/*
 * CarPlay wired USB bring-up: the first step of a CarPlay session.
 *
 * When an iPhone is plugged in it enumerates in its ordinary modes (PTP / iPod). To start
 * CarPlay the host sends Apple's vendor "set mode" request on the default control pipe; the
 * phone then re-enumerates and exposes the usbmux interface (and an IP-over-USB network
 * interface) that "Trust this computer", lockdown, iAP2 and AirPlay all ride on.
 *
 * Protocol constants below are facts about Apple's interface (request numbers and USB class
 * codes), confirmed against the BMW cic-mmi project and our own car logs; the code here is
 * our own. The exact class of the network interface the phone exposes *after* the switch is
 * not yet confirmed on this hardware, so the detector accepts either CDC-NCM or Apple-vendor
 * networking and reports what it finds — that is one of the things the first car test settles.
 */
#ifndef CP_USB_H
#define CP_USB_H

#define CP_APPLE_VID 0x05ac

/* Apple vendor requests on the default control pipe. Direction is IN (bmRequestType 0xC0):
 * the request type passed to the USB stack is vendor|device (0x40); the IN bit comes from the
 * transfer direction. The phone re-enumerates after it. */
#define CP_REQ_SET_MODE   0x52    /* bRequest; wIndex selects the mode */
#define CP_MODE_CARPLAY   0x04    /* wIndex value that selects the CarPlay configuration */

/* Interface we must find after the switch (the solid marker that CarPlay mode is active). */
#define CP_IF_USBMUX_CLASS 0xff
#define CP_IF_USBMUX_SUB   0xfe
#define CP_IF_USBMUX_PROTO 0x02   /* Apple USB multiplexer: trust/lockdown/iAP2 run over it */

/* Networking after the switch may appear as CDC-NCM (02/0d) or Apple vendor net (ff/fd/xx);
 * accepted either way and reported, not required, until the car confirms which. */
#define CP_IF_NCM_CLASS    0x02
#define CP_IF_NCM_SUB      0x0d
#define CP_IF_APPLENET_CLASS 0xff
#define CP_IF_APPLENET_SUB   0xfd

enum cp_usb_state {
    CP_USB_IDLE,          /* nothing plugged in yet */
    CP_USB_IPHONE_SEEN,   /* an Apple device enumerated, not yet in CarPlay mode */
    CP_USB_SWITCH_SENT,   /* set-mode(CarPlay) sent, waiting for re-enumeration */
    CP_USB_CARPLAY_READY, /* re-enumerated with usbmux present, configuration selected */
    CP_USB_ERROR
};

/* What the bring-up found. iface numbers are -1 when not present. */
struct cp_usb_result {
    int configuration;   /* the configuration number selected for CarPlay */
    int usbmux_iface;     /* ff/fe/02 */
    int net_iface;        /* the IP-over-USB interface, if any */
    int net_class, net_sub, net_proto;  /* what class it turned out to be */
    /* the bulk channels, as the phone's own description lists them (endpoint descriptors, 7 bytes; [0] = 0: none) */
    unsigned char mux_in[8], mux_out[8], net_in[8], net_out[8];
    int net_data, net_alt;    /* the network's data interface and the setting in which it carries data */
    int networks;             /* how many this configuration offers */
    unsigned char net_note[8]; /* that channel, as the phone describes it */
    int net_notify;           /* the control interface has its own notification channel */
};

struct cp_usb_cb {
    void (*log)(void *ctx, const char *line);
    void (*state)(void *ctx, enum cp_usb_state s);
};

struct cp_usb;

/* The attached CarPlay device after a successful bring-up, for the usbmux bulk adapter
 * (cp_usb_mux.*). Opaque QNX libusbdi handle; NULL until CP_USB_CARPLAY_READY. */
struct usbd_device;
struct usbd_device *cp_usb_device(struct cp_usb *u);
/* A handle of its own for one interface: each transfer carries the interface number of its handle. NULL on failure; cp_usb_detach it. */
struct usbd_device *cp_usb_attach_iface(struct cp_usb *u, int configuration, int iface);
void cp_usb_detach(struct usbd_device *d);

/* Opens the USB stack and starts listening for devices. NULL on failure. */
struct cp_usb *cp_usb_open(const struct cp_usb_cb *cb, void *ctx);

/* Drives: wait for an iPhone, send set-mode(CarPlay), wait for the usbmux interface, select
 * the CarPlay configuration. Blocks up to timeout_ms. Returns the final state; on
 * CP_USB_CARPLAY_READY, *res is filled. */
enum cp_usb_state cp_usb_bring_up(struct cp_usb *u, int timeout_ms, struct cp_usb_result *res);

void cp_usb_close(struct cp_usb *u);

#endif /* CP_USB_H */
