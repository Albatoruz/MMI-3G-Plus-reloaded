/* A pretend USB service: the car's phone module is there from the start, an iPhone comes after FAKE_IPHONE_MS (none: never).
 * The iPhone's configurations are made up in the usual shape (pictures / iPod / usbmux / usbmux + network), not a recording.
 * As seen in the car on 2026-12-29: one call with configuration 1 when it is plugged in, Audi's driver then takes configuration 2 ("now" sees that)
 * and it goes with one call for each interface. FAKE_GONE_MS: unplugged after that; FAKE_AGAIN_MS: plugged in again after that, and stays.
 * FAKE_IPHONE_BAD=1: the second configuration's bytes are broken. Reading the serial number string ends the program with an error. */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/usbdi.h>
static usbd_funcs_t *f; static pthread_t th;
static usbd_device_descriptor_t dd = {18, 1, 0x0200, 0, 0, 0, 64, 0x05ac, 0x12a8, 0x1402, 1, 2, 3, 4};
static const unsigned char ptp[] = {9,4,0,0,3,6,1,1,14, 7,5,0x02,2,0,2,0, 7,5,0x81,2,0,2,0, 7,5,0x82,3,64,0,10};
static const unsigned char ipod[] = {9,4,0,0,0,1,1,0,0, 9,0x24,1,0,1,30,0,1,1, 9,4,1,0,0,1,2,0,0, 9,4,1,1,1,1,2,0,0, 9,5,0x81,1,192,0,4,0,0, 9,4,2,0,1,3,0,0,0, 9,0x21,0x11,1,0,1,0x22,208,0, 7,5,0x83,3,64,0,1};
static const unsigned char mux[] = {9,4,1,0,2,255,254,2,7, 7,5,0x04,2,0,2,0, 7,5,0x85,2,0,2,0};
static const unsigned char net[] = {9,4,2,0,0,255,253,1,9, 9,4,2,1,2,255,253,1,9, 7,5,0x86,2,0,2,0, 7,5,0x05,2,0,2,0};
static int build(int i, unsigned char *b)
{
    int n = 9, k;
#define ADD(x) (memcpy(b + n, x, sizeof x), n += sizeof x)
    if (i == 1) ADD(ipod); else ADD(ptp);
    if (i >= 2) ADD(mux);
    if (i == 3) ADD(net);
    k = i == 1 ? 3 : i;
    b[0] = 9; b[1] = 2; b[2] = n; b[3] = n >> 8; b[4] = i == 3 ? 3 : i == 1 ? 3 : i == 2 ? 2 : 1; b[5] = i + 1; b[6] = 4 + (k > 3 ? 3 : i); b[7] = 0xc0; b[8] = 250;
    if (i == 1 && getenv("FAKE_IPHONE_BAD")) b[9] = 0;
    return n;
}
static void call(int bus, int dev, int v, int p, int cls, int sub, int prot, int cfg, int ifc)
{
    usbd_device_instance_t in = {bus, dev, 1, {v, p, cls, sub, prot}, cfg, ifc, 0};
    f->insertion(0, &in);
}
static void leave(void)
{
    usbd_device_instance_t in = {1, 1, 1, {0x05ac, 0x12a8, 0, 0, 0}, 1, 0, 0}; int i;
    for (i = 0; i < 3; i++) f->removal(0, &in);
}
static void *run(void *x)
{
    char *w = getenv("FAKE_IPHONE_MS"), *g = getenv("FAKE_GONE_MS"), *a = getenv("FAKE_AGAIN_MS"); (void)x;
    call(0, 1, 0x1bc7, 0x1003, 0xff, 0xff, 0xff, 1, 0); call(0, 1, 0x1bc7, 0x1003, 0xff, 0xff, 0xff, 1, 1);
    if (!w) return 0;
    if (__argc > 1 && !strcmp(__argv[1], "now")) {
        call(1, 1, 0x05ac, 0x12a8, 1, 1, 0, 2, 0); call(1, 1, 0x05ac, 0x12a8, 1, 2, 0, 2, 1); call(1, 1, 0x05ac, 0x12a8, 3, 0, 0, 2, 2);
        return 0;
    }
    usleep(atoi(w) * 1000); call(1, 1, 0x05ac, 0x12a8, 6, 1, 1, 1, 0);
    if (!g) return 0;
    usleep(atoi(g) * 1000); leave();
    if (!a) return 0;
    usleep(atoi(a) * 1000); call(1, 1, 0x05ac, 0x12a8, 6, 1, 1, 1, 0);
    return 0;
}
int usbd_connect(usbd_connect_parm_t *p, struct usbd_connection **c) { if (getenv("FAKE_USB_DEAD")) return ENOENT; f = p->funcs; *c = 0; return pthread_create(&th, 0, run, 0); }
int usbd_disconnect(struct usbd_connection *c) { (void)c; return 0; }
int usbd_attach(struct usbd_connection *c, usbd_device_instance_t *in, size_t n, struct usbd_device **d) { (void)c; (void)n; if (in->ident.vendor != 0x05ac) abort(); *d = (struct usbd_device *)&dd; return 0; }
int usbd_detach(struct usbd_device *d) { (void)d; return 0; }
int usbd_topology_ext(struct usbd_connection *c, _uint8 b, usbd_bus_topology_t *t) { (void)c; (void)b; t->ports[1].upstream_port = 1; t->ports[1].upstream_port_speed = 2; return 0; }
usbd_device_descriptor_t *usbd_device_descriptor(struct usbd_device *d, struct usbd_desc_node **n) { (void)d; (void)n; return &dd; }
int usbd_descriptor(struct usbd_device *d, int set, _uint8 type, _uint16 rt, _uint8 i, _uint16 l, _uint8 *b, size_t n)
{
    unsigned char t[512]; int k; (void)d; (void)l;
    if (set || type != 2 || rt || i > 3) { fprintf(stderr, "FORBIDDEN USB REQUEST\n"); exit(99); }
    k = build(i, t); memcpy(b, t, (size_t)k < n ? (size_t)k : n); return 0;
}
char *usbd_string(struct usbd_device *d, _uint8 i, int l)
{
    static char *s[] = {"", "Apple Inc.", "iPhone", 0, "PTP", "iPod USB Interface", "PTP + Apple Mobile Device", "Apple USB Multiplexor", "?", "Apple USB Ethernet"};
    (void)d; (void)l;
    if (i == 3) { fprintf(stderr, "THE SERIAL NUMBER WAS READ\n"); exit(98); }
    return i < 10 ? s[i] : 0;
}
void *usbd_alloc(size_t n) { return malloc(n); }
void usbd_free(void *p) { free(p); }
