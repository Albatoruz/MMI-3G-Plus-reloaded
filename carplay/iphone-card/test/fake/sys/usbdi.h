/* PC stand-in for QNX's <sys/usbdi.h>: only what iphone-usb.c uses. Behaviour: fakeusb.c */
#ifndef FAKE_USBDI_H
#define FAKE_USBDI_H
#include <stddef.h>
#include <stdint.h>
typedef uint8_t _uint8; typedef uint16_t _uint16; typedef uint32_t _uint32; typedef int32_t _int32;
#define SIGHUP 1   /* Windows has none */
#define USB_VERSION 0x0110
#define USBD_VERSION 0x0101
#define USBD_CONNECT_WAIT 60
#define USBD_CONNECT_WILDCARD 0xFFFFFFFFu
#define USB_DESC_CONFIGURATION 2
#define USB_RECIPIENT_DEVICE 0
#define USB_TYPE_STANDARD 0
struct usbd_connection; struct usbd_device; struct usbd_desc_node;
typedef struct { _uint8 bLength, bDescriptorType; _uint16 bcdUSB; _uint8 bDeviceClass, bDeviceSubClass, bDeviceProtocol, bMaxPacketSize0; _uint16 idVendor, idProduct, bcdDevice;
    _uint8 iManufacturer, iProduct, iSerialNumber, bNumConfigurations; } usbd_device_descriptor_t;
typedef struct { _uint32 vendor, device, dclass, subclass, protocol; } usbd_device_ident_t;
typedef struct { _uint8 path, devno; _uint16 generation; usbd_device_ident_t ident; _uint32 config, iface, alternate; } usbd_device_instance_t;
typedef struct { _uint32 nentries; void (*insertion)(struct usbd_connection *, usbd_device_instance_t *); void (*removal)(struct usbd_connection *, usbd_device_instance_t *);
    void (*event)(struct usbd_connection *, usbd_device_instance_t *, _uint16); } usbd_funcs_t;
#define _USBDI_NFUNCS ((sizeof(usbd_funcs_t) - sizeof(_uint32)) / sizeof(void *))
typedef struct { _uint8 upstream_devno, upstream_port, upstream_port_speed, upstream_hc, _reserved[4]; } usbd_port_attachment_t;
typedef struct { usbd_port_attachment_t ports[64]; } usbd_bus_topology_t;
typedef struct { const char *path; _uint16 vusb, vusbd; _uint32 flags; _int32 argc; char **argv; _uint32 evtbufsz; usbd_device_ident_t *ident; usbd_funcs_t *funcs;
    _uint16 connect_wait; _uint8 evtprio, _reserved[13]; } usbd_connect_parm_t;
int usbd_connect(usbd_connect_parm_t *, struct usbd_connection **); int usbd_disconnect(struct usbd_connection *);
int usbd_attach(struct usbd_connection *, usbd_device_instance_t *, size_t, struct usbd_device **); int usbd_detach(struct usbd_device *);
int usbd_topology_ext(struct usbd_connection *, _uint8, usbd_bus_topology_t *);
usbd_device_descriptor_t *usbd_device_descriptor(struct usbd_device *, struct usbd_desc_node **);
int usbd_descriptor(struct usbd_device *, int, _uint8, _uint16, _uint8, _uint16, _uint8 *, size_t);
char *usbd_string(struct usbd_device *, _uint8, int); void *usbd_alloc(size_t); void usbd_free(void *);
#endif
