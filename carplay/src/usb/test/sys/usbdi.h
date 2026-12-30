/* PC stand-in for QNX's <sys/usbdi.h>: only the subset cp_usb_qnx.c uses, enough to drive the
 * CarPlay role switch against the fake in fake_usbd.c. Not the real header. */
#ifndef FAKE_CP_USBDI_H
#define FAKE_CP_USBDI_H
#include <stddef.h>
#include <stdint.h>
typedef uint8_t _uint8; typedef uint16_t _uint16; typedef uint32_t _uint32; typedef int32_t _int32;

#define USB_VERSION 0x0110
#define USBD_VERSION 0x0101
#define USBD_CONNECT_WAIT 60
#define USBD_CONNECT_WILDCARD 0xFFFFFFFFu

#define USB_DESC_CONFIGURATION 2
#define USB_RECIPIENT_DEVICE    0
#define USB_RECIPIENT_INTERFACE 1
#define USB_TYPE_STANDARD 0x00
#define USB_TYPE_VENDOR   0x40

#define URB_DIR_IN         0x00000001
#define URB_DIR_OUT        0x00000002
#define URB_SHORT_XFER_OK  0x00000010

struct usbd_connection; struct usbd_device; struct usbd_desc_node; struct usbd_pipe; struct usbd_urb;
typedef struct usbd_descriptors usbd_descriptors_t;   /* opaque: only cast to */

typedef struct { _uint8 bLength, bDescriptorType; _uint16 bcdUSB; _uint8 bDeviceClass, bDeviceSubClass,
    bDeviceProtocol, bMaxPacketSize0; _uint16 idVendor, idProduct, bcdDevice;
    _uint8 iManufacturer, iProduct, iSerialNumber, bNumConfigurations; } usbd_device_descriptor_t;
typedef struct { _uint32 vendor, device, dclass, subclass, protocol; } usbd_device_ident_t;
typedef struct { _uint8 path, devno; _uint16 generation; usbd_device_ident_t ident;
    _uint32 config, iface, alternate; } usbd_device_instance_t;
typedef struct { _uint32 nentries;
    void (*insertion)(struct usbd_connection *, usbd_device_instance_t *);
    void (*removal)(struct usbd_connection *, usbd_device_instance_t *);
    void (*event)(struct usbd_connection *, usbd_device_instance_t *, _uint16); } usbd_funcs_t;
#define _USBDI_NFUNCS ((sizeof(usbd_funcs_t) - sizeof(_uint32)) / sizeof(void *))
typedef struct { const char *path; _uint16 vusb, vusbd; _uint32 flags; _int32 argc; char **argv;
    _uint32 evtbufsz; usbd_device_ident_t *ident; usbd_funcs_t *funcs; _uint16 connect_wait;
    _uint8 evtprio, _reserved[13]; } usbd_connect_parm_t;

int usbd_connect(usbd_connect_parm_t *, struct usbd_connection **);
int usbd_disconnect(struct usbd_connection *);
int usbd_attach(struct usbd_connection *, usbd_device_instance_t *, size_t, struct usbd_device **);
int usbd_detach(struct usbd_device *);
usbd_device_descriptor_t *usbd_device_descriptor(struct usbd_device *, struct usbd_desc_node **);
int usbd_descriptor(struct usbd_device *, int, _uint8, _uint16, _uint8, _uint16, _uint8 *, size_t);
int usbd_open_pipe(struct usbd_device *, usbd_descriptors_t *, struct usbd_pipe **);
int usbd_close_pipe(struct usbd_pipe *);
struct usbd_urb *usbd_alloc_urb(struct usbd_urb *);
struct usbd_urb *usbd_free_urb(struct usbd_urb *);
int usbd_setup_vendor(struct usbd_urb *, _uint32 flags, _uint16 request, _uint16 rtype,
                      _uint16 value, _uint16 index, void *addr, _uint32 len);
int usbd_setup_bulk(struct usbd_urb *, _uint32 flags, void *addr, _uint32 len);
int usbd_abort_pipe(struct usbd_pipe *);
int usbd_select_config(struct usbd_device *, _uint8);
int usbd_select_interface(struct usbd_device *, _uint8, _uint8);
typedef struct { _uint8 bLength, bDescriptorType, bInterfaceNumber, bAlternateSetting, bNumEndpoints, bInterfaceClass, bInterfaceSubClass, bInterfaceProtocol, iInterface; } usbd_interface_descriptor_t;
typedef struct { _uint8 bLength, bDescriptorType, bEndpointAddress, bmAttributes; _uint16 wMaxPacketSize; _uint8 bInterval; } usbd_endpoint_descriptor_t;
usbd_interface_descriptor_t *usbd_interface_descriptor(struct usbd_device *, _uint8 cfg, _uint8 ifc, _uint8 alt, struct usbd_desc_node **);
usbd_endpoint_descriptor_t *usbd_endpoint_descriptor(struct usbd_device *, _uint8 cfg, _uint8 ifc, _uint8 alt, _uint8 ep, struct usbd_desc_node **);
int usbd_io(struct usbd_urb *, struct usbd_pipe *,
            void (*)(struct usbd_urb *, struct usbd_pipe *, void *), void *, _uint32);
int usbd_urb_status(struct usbd_urb *, _uint32 *, _uint32 *);
void *usbd_alloc(size_t); void usbd_free(void *);
#endif
