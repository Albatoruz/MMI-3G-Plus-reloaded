/* Link test for the AA USB path: connect to io-usb as a client and list devices (no AOA requests). */
#include <stdio.h>
#include <string.h>
#include <sys/usbdi.h>
static void ins(struct usbd_connection *c, usbd_device_instance_t *in)
{
    (void)c;
    printf("USB device %04x:%04x class %02x\n", (unsigned)in->ident.vendor, (unsigned)in->ident.device,
           (unsigned)in->ident.dclass);
}
int main(void)
{
    usbd_device_ident_t any = {USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD,
                               USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD};
    usbd_funcs_t funcs = {_USBDI_NFUNCS, ins, 0, 0};
    usbd_connect_parm_t cp;
    struct usbd_connection *conn;
    memset(&cp, 0, sizeof cp);
    cp.vusb = USB_VERSION; cp.vusbd = USBD_VERSION; cp.ident = &any; cp.funcs = &funcs;
    cp.connect_wait = USBD_CONNECT_WAIT;
    if (usbd_connect(&cp, &conn) != 0) { printf("usbd_connect failed\n"); return 1; }
    usbd_disconnect(conn);
    return 0;
}
