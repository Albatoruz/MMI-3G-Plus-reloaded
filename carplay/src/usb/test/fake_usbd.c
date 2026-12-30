/* A pretend QNX USB stack for the CarPlay role-switch test. Models one iPhone:
 *
 *   - it enumerates with configuration 1 (PTP) active;
 *   - when the driver sends Apple's set-mode(CarPlay) request (vendor 0x52), it re-enumerates
 *     (removal, then insertion) with NO configuration active and a new configuration 6: CDC-NCM (02/0d) on
 *     interface 3, its data interface 4 (alternate 1), usbmux (ff/fe/02) on 5. That is what a car saw;
 *   - FAKE_NO_SWITCH=1: it ignores the request and never re-enumerates (to test the timeout).
 *
 * The configuration shapes are made up in the usual Apple layout, not a capture. The post-switch
 * network class (02/0d here) is a plausible guess; the real one is confirmed in the car, and the
 * driver accepts either CDC-NCM or Apple-vendor networking.
 */
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/usbdi.h>

static usbd_funcs_t *F;
static struct usbd_connection *CONN = (struct usbd_connection *)1;
static pthread_t TH;
static volatile int g_switched, g_stop, g_active = 1;
int fake_selects, fake_alt;                     /* what the driver did */

static usbd_device_descriptor_t DD = {18, 1, 0x0200, 0, 0, 0, 64, 0x05ac, 0x12a8, 0x1402, 1, 2, 0, 4};

/* interface descriptor: {len,type=4,ifnum,alt,numEp,class,sub,proto,iIface} */
#define IF(ifn, cls, sub, pr) 9,4,(ifn),0,0,(cls),(sub),(pr),0
static const unsigned char IF_PTP[]   = { IF(0, 0x06, 0x01, 0x01) };
static const unsigned char IF_IPOD[]  = { IF(0, 0x01, 0x01, 0x00) };
static const unsigned char IF_MUX[]   = { IF(1, 0xff, 0xfe, 0x02) };
static const unsigned char IF_NET[]   = { IF(2, 0xff, 0xfd, 0x01) };
static const unsigned char IF_NCM[]   = { IF(3, 0x02, 0x0d, 0x00) };
static const unsigned char IF_DATA[]  = { IF(4, 0x0a, 0x00, 0x01) };
static const unsigned char IF_MUX5[]  = { IF(5, 0xff, 0xfe, 0x02) };

/* Builds configuration descriptor for index i (0..4); configuration value = i+1. */
static int build_cfg(int i, unsigned char *b)
{
    int n = 9, nif = 0;
#define ADD(x) (memcpy(b + n, x, sizeof x), n += sizeof x, nif++)
    if (i == 0) { ADD(IF_PTP); }
    else if (i == 1) { ADD(IF_IPOD); }
    else if (i == 2) { ADD(IF_PTP); ADD(IF_MUX); }
    else if (i == 3) { ADD(IF_PTP); ADD(IF_MUX); ADD(IF_NET); }
    else if (i == 4) { ADD(IF_PTP); }
    else { ADD(IF_NCM); ADD(IF_DATA); ADD(IF_MUX5); }     /* i == 5: the CarPlay configuration */
    b[0] = 9; b[1] = 2; b[2] = n & 0xff; b[3] = n >> 8; b[4] = nif; b[5] = i + 1;
    b[6] = 0; b[7] = 0xc0; b[8] = 250;
    return n;
}

static void insert(int cfg)
{
    usbd_device_instance_t in;
    memset(&in, 0, sizeof in);
    in.path = 1; in.devno = 1; in.ident.vendor = 0x05ac; in.ident.device = 0x12a8;
    in.ident.dclass = 0; in.config = cfg; in.iface = 0;
    F->insertion(CONN, &in);
}
static void removal(void)
{
    usbd_device_instance_t in;
    memset(&in, 0, sizeof in);
    in.path = 1; in.devno = 1; in.ident.vendor = 0x05ac; in.ident.device = 0x12a8;
    F->removal(CONN, &in);
}

static void *run(void *x)
{
    (void)x;
    usleep(10000);
    g_active = 1;
    insert(1);                                  /* iPhone plugged in: PTP active */
    if (getenv("FAKE_NO_SWITCH"))
        return 0;
    while (!g_switched && !g_stop)
        usleep(5000);
    if (g_stop)
        return 0;
    usleep(30000);                              /* the phone re-enumerates */
    removal();
    g_active = 0; DD.bNumConfigurations = 6;
    insert(0);                                  /* back, nothing selected */
    return 0;
}

/* --- the usbd_* surface cp_usb_qnx.c calls --- */
int usbd_connect(usbd_connect_parm_t *p, struct usbd_connection **c)
{
    F = p->funcs; *c = CONN;
    return pthread_create(&TH, 0, run, 0);
}
int usbd_disconnect(struct usbd_connection *c) { (void)c; g_stop = 1; pthread_join(TH, 0); return 0; }
int usbd_attach(struct usbd_connection *c, usbd_device_instance_t *in, size_t n, struct usbd_device **d)
{ (void)c; (void)n; if (in->ident.vendor != 0x05ac) return -1; *d = (struct usbd_device *)&DD; return 0; }
int usbd_detach(struct usbd_device *d) { (void)d; return 0; }
usbd_device_descriptor_t *usbd_device_descriptor(struct usbd_device *d, struct usbd_desc_node **n)
{ (void)d; if (n) *n = 0; return &DD; }
int usbd_descriptor(struct usbd_device *d, int set, _uint8 type, _uint16 rt, _uint8 i, _uint16 l,
                    _uint8 *b, size_t n)
{
    unsigned char t[256]; int k;
    (void)d; (void)rt; (void)l;
    if (set || type != USB_DESC_CONFIGURATION || i >= DD.bNumConfigurations)
        return -1;
    k = build_cfg(i, t);
    memcpy(b, t, (size_t)k < n ? (size_t)k : n);
    return 0;
}

struct fake_urb { _uint16 request, index, len; void *addr; _uint32 status, got, flags, blen; };
int usbd_select_config(struct usbd_device *d, _uint8 c) { (void)d; fake_selects++; g_active = c; return 0; }
int usbd_select_interface(struct usbd_device *d, _uint8 i, _uint8 a) { (void)d; if (g_active != 6) return -1; if (i == 4) fake_alt = a; return 0; }
usbd_interface_descriptor_t *usbd_interface_descriptor(struct usbd_device *d, _uint8 c, _uint8 i, _uint8 a, struct usbd_desc_node **n)
{
    static usbd_interface_descriptor_t data = {9,4,4,1,2,0x0a,0,1,0}, mux = {9,4,5,0,2,0xff,0xfe,2,0};
    (void)d; (void)n;
    return c != 6 ? 0 : i == 4 && a == 1 ? &data : i == 5 && !a ? &mux : 0;
}
usbd_endpoint_descriptor_t *usbd_endpoint_descriptor(struct usbd_device *d, _uint8 c, _uint8 i, _uint8 a, _uint8 e, struct usbd_desc_node **n)
{
    static usbd_endpoint_descriptor_t ep[4] = {{7,5,0x88,2,512,0},{7,5,0x06,2,512,0},{7,5,0x85,2,512,0},{7,5,0x04,2,512,0}};
    (void)d; (void)c; (void)a; (void)n;
    return e > 1 ? 0 : &ep[(i == 5) * 2 + e];
}
/* bulk: what goes out on an endpoint comes back on its partner, one transfer at a time */
static pthread_mutex_t BM = PTHREAD_MUTEX_INITIALIZER;
static struct { unsigned char b[64][16384]; int n[64]; unsigned in, out; } Q[2];
int usbd_setup_bulk(struct usbd_urb *u, _uint32 flags, void *addr, _uint32 len)
{ struct fake_urb *f = (struct fake_urb *)u; f->request = 0; f->flags = flags; f->addr = addr; f->blen = len; return 0; }
int usbd_abort_pipe(struct usbd_pipe *p) { (void)p; return 0; }
int usbd_open_pipe(struct usbd_device *d, usbd_descriptors_t *desc, struct usbd_pipe **p)
{ (void)d; *p = (struct usbd_pipe *)(size_t)((unsigned char *)desc)[2]; if (((unsigned char *)desc)[1] == 1) *p = (struct usbd_pipe *)1; return 0; }
int usbd_close_pipe(struct usbd_pipe *p) { (void)p; return 0; }
struct usbd_urb *usbd_alloc_urb(struct usbd_urb *link)
{ (void)link; return (struct usbd_urb *)calloc(1, sizeof(struct fake_urb)); }
struct usbd_urb *usbd_free_urb(struct usbd_urb *u) { free(u); return 0; }
int usbd_setup_vendor(struct usbd_urb *u, _uint32 flags, _uint16 request, _uint16 rtype,
                      _uint16 value, _uint16 index, void *addr, _uint32 len)
{
    struct fake_urb *f = (struct fake_urb *)u;
    (void)flags; (void)rtype; (void)value;
    f->request = request; f->index = index; f->addr = addr; f->len = (_uint16)len;
    return 0;
}
int usbd_io(struct usbd_urb *u, struct usbd_pipe *p,
            void (*cb)(struct usbd_urb *, struct usbd_pipe *, void *), void *h, _uint32 to)
{
    struct fake_urb *f = (struct fake_urb *)u;
    (void)p; (void)cb; (void)h; (void)to;
    if (f->request == 0x52) {                   /* set-mode: trigger re-enumeration */
        if (f->addr && f->len) ((unsigned char *)f->addr)[0] = 0x00;
        f->got = f->len; f->status = 0;
        g_switched = 1;
        return 0;
    }
    f->got = 0; f->status = 0;
    if ((size_t)p > 1) {
        int q = (size_t)p == 0x85 || (size_t)p == 0x04, ms;
        for (ms = 0; ms <= (int)to; ms += 2) {
            pthread_mutex_lock(&BM);
            if (f->flags & URB_DIR_OUT) {
                if (Q[q].in - Q[q].out < 64) { memcpy(Q[q].b[Q[q].in % 64], f->addr, f->blen); Q[q].n[Q[q].in++ % 64] = (int)f->blen; f->got = f->blen; pthread_mutex_unlock(&BM); return 0; }
            } else if (Q[q].in != Q[q].out) { f->got = (_uint32)Q[q].n[Q[q].out % 64]; memcpy(f->addr, Q[q].b[Q[q].out++ % 64], f->got); pthread_mutex_unlock(&BM); return 0; }
            pthread_mutex_unlock(&BM);
            usleep(2000);
        }
        return ETIMEDOUT;
    }
    return 0;
}
int usbd_urb_status(struct usbd_urb *u, _uint32 *st, _uint32 *len)
{ struct fake_urb *f = (struct fake_urb *)u; if (st) *st = f->status; if (len) *len = f->got; return 0; }
void *usbd_alloc(size_t n) { return malloc(n); }
void usbd_free(void *p) { free(p); }
