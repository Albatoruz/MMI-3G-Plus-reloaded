/* MMI (QNX 6.3.2 io-usb, libusbdi.so.2) USB transport: AOA switch + accessory bulk pipes.
 * Adapted from the BMW CIC project's src/libcicaa/aa_usb_qnx.c (PolyForm Noncommercial 1.0.0,
 * https://polyformproject.org/licenses/noncommercial/1.0.0 ; personal use), which runs in cars on the
 * same QNX 6.3.2 USB stack: asynchronous usbd_io with completion callbacks, one IN URB kept pending,
 * the "accessory already active -> AOA restart + 8 s" recovery (also confirmed with an Android phone
 * on the PC, 2026-12-22). Not yet run on the MMI. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <pthread.h>
#include <sys/usbdi.h>
#include "aa.h"

#define GOOGLE_VID 0x18d1
#define AOA_PID_ACC 0x2d00
#define AOA_PID_ACC_ADB 0x2d01
#define APPLE_VID 0x05ac
#define TELIT_VID 0x1bc7          /* the car's own phone module: never touch it */
#define MAXDEV 32

static usbd_device_instance_t g_inst[MAXDEV];
static int g_ninst;
/* already asked, not an Android phone. By bus AND device number: every USB bus of the MMI counts from 1, the
 * car's built-in modem and the phone are both number 1 (car test 2) */
static unsigned char g_rejected[256][256];
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
static struct usbd_connection *g_conn;
static struct usbd_device *g_acc;
static struct usbd_pipe *g_pin, *g_pout;
static struct usbd_urb *g_urb_in, *g_urb_out;
static unsigned char *g_bin, *g_bout;

static void ins(struct usbd_connection *c, usbd_device_instance_t *in)
{
    (void)c;
    pthread_mutex_lock(&g_mx);
    if (g_ninst < MAXDEV) g_inst[g_ninst++] = *in;
    pthread_mutex_unlock(&g_mx);
    aa_log("USB insert bus %d devno=%d %04x:%04x class %02x if %d", in->path, in->devno, (unsigned)in->ident.vendor,
           (unsigned)in->ident.device, (unsigned)in->ident.dclass, (int)in->iface);
}
static void rem(struct usbd_connection *c, usbd_device_instance_t *in)
{
    int i;
    (void)c;
    pthread_mutex_lock(&g_mx);
    for (i = 0; i < g_ninst; ++i)
        if (g_inst[i].path == in->path && g_inst[i].devno == in->devno) { g_inst[i] = g_inst[--g_ninst]; --i; }
    g_rejected[in->path][in->devno] = 0;
    pthread_mutex_unlock(&g_mx);
    aa_log("USB remove bus %d devno=%d", in->path, in->devno);
}

static int ctl(struct usbd_pipe *p, int dir_in, int req, int val, int idx, void *data, int len)
{
    struct usbd_urb *u = usbd_alloc_urb(0);
    unsigned char *b = len ? usbd_alloc(len) : 0;
    _uint32 st = 0, got = 0;
    int rc;
    if (!u || (len && !b)) return -100;
    if (!dir_in && len) memcpy(b, data, len);
    usbd_setup_vendor(u, dir_in ? URB_DIR_IN : URB_DIR_OUT, req, USB_TYPE_VENDOR | USB_RECIPIENT_DEVICE,
                      val, idx, b, len);
    rc = usbd_io(u, p, 0, 0, 2000);
    usbd_urb_status(u, &st, &got);
    if (dir_in && b && rc == 0) memcpy(data, b, got < (unsigned)len ? got : (unsigned)len);
    if (b) usbd_free(b);
    usbd_free_urb(u);
    if (rc) return rc;
    if ((st & USBD_URB_STATUS_MASK) != USBD_STATUS_CMP) return -101;
    return (int)got;
}

static struct usbd_pipe *open_ctl(struct usbd_device *dev)
{
    struct usbd_desc_node *node;
    usbd_device_descriptor_t *dd = usbd_device_descriptor(dev, &node);
    struct usbd_pipe *p = 0;
    if (!dd || usbd_open_pipe(dev, (usbd_descriptors_t *)dd, &p) != 0) return 0;
    return p;
}

static int find_inst(int acc_only, usbd_device_instance_t *out)
{
    int i, found = 0;
    pthread_mutex_lock(&g_mx);
    for (i = 0; i < g_ninst && !found; ++i) {
        usbd_device_instance_t *d = &g_inst[i];
        unsigned v = d->ident.vendor, p = d->ident.device, c = d->ident.dclass;
        if (acc_only) {
            if (v == GOOGLE_VID && (p == AOA_PID_ACC || p == AOA_PID_ACC_ADB) && d->iface == 0) { *out = *d; found = 1; }
        } else if (!g_rejected[d->path][d->devno] && v != APPLE_VID && v != TELIT_VID && (c == 0x06 || c == 0xff || c == 0x00 || c == 0xef) && d->iface == 0 &&
                   !(v == GOOGLE_VID && (p == AOA_PID_ACC || p == AOA_PID_ACC_ADB))) {
            *out = *d; found = 1;        /* phone candidate: MTP/PTP, vendor, composite, misc */
        }
    }
    pthread_mutex_unlock(&g_mx);
    return found;
}

static int aoa_switch(usbd_device_instance_t *in)
{
    static const char *ids[6] = {"Android", "Android Auto", "Android Auto", "2.0.1",
                                 "https://www.android.com/auto/", "HU-MMI3G-0001"};
    struct usbd_device *dev = 0;
    struct usbd_pipe *p;
    unsigned char ver[2] = {0, 0};
    int rc, i, proto;
    if (usbd_attach(g_conn, in, 0, &dev)) return -1;
    p = open_ctl(dev);
    if (!p) { usbd_detach(dev); return -1; }
    rc = ctl(p, 1, 51, 0, 0, ver, 2);
    proto = ver[0] | (ver[1] << 8);
    if (rc < 2 || proto < 1) { usbd_close_pipe(p); usbd_detach(dev); return -2; }
    for (i = 0; i < 6; ++i) ctl(p, 0, 52, 0, i, (void *)ids[i], (int)strlen(ids[i]) + 1);
    rc = ctl(p, 0, 53, 0, 0, 0, 0);
    aa_log("USB: %04x:%04x AOA protocol %d, START rc=%d", (unsigned)in->ident.vendor,
           (unsigned)in->ident.device, proto, rc);
    usbd_close_pipe(p);
    usbd_detach(dev);
    return proto;
}

static int open_accessory(usbd_device_instance_t *in)
{
    struct usbd_desc_node *root = 0, *node;
    usbd_descriptors_t *d;
    int i;
    if (usbd_attach(g_conn, in, 0, &g_acc)) return -1;
    usbd_interface_descriptor(g_acc, (_uint8)in->config, (_uint8)in->iface, (_uint8)in->alternate, &root);
    for (i = 0; (d = usbd_parse_descriptors(g_acc, root, USB_DESC_ENDPOINT, i, &node)) != 0; ++i) {
        unsigned addr = d->endpoint.bEndpointAddress, attr = d->endpoint.bmAttributes;
        if ((attr & 3) != USB_ATTRIB_BULK) continue;
        if ((addr & USB_ENDPOINT_IN) && !g_pin) usbd_open_pipe(g_acc, d, &g_pin);
        else if (!(addr & USB_ENDPOINT_IN) && !g_pout) usbd_open_pipe(g_acc, d, &g_pout);
    }
    if (!g_pin || !g_pout) return -2;
    g_urb_in = usbd_alloc_urb(0); g_urb_out = usbd_alloc_urb(0);
    g_bin = usbd_alloc(16384); g_bout = usbd_alloc(65536 + 64);
    return (g_urb_in && g_urb_out && g_bin && g_bout) ? 0 : -3;
}

/* usbd_io() completes asynchronously on this io-usb (CIC car log): wait on a condvar */
typedef struct { pthread_mutex_t m; pthread_cond_t c; volatile int done; } xw_t;
static xw_t g_wout = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, 0};
static xw_t g_win = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, 0};
static int g_in_pending;
static unsigned g_rem_off, g_rem_len;

static void xfer_cb(struct usbd_urb *u, struct usbd_pipe *p, void *h)
{
    xw_t *w = (xw_t *)h;
    (void)u; (void)p;
    pthread_mutex_lock(&w->m); w->done = 1; pthread_cond_broadcast(&w->c); pthread_mutex_unlock(&w->m);
}
static int xw_wait(xw_t *w, int ms)
{
    struct timespec ts;
    int r = 0;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += ms / 1000;
    ts.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
    pthread_mutex_lock(&w->m);
    while (!w->done && r == 0) r = pthread_cond_timedwait(&w->c, &w->m, &ts);
    r = w->done;
    pthread_mutex_unlock(&w->m);
    return r;
}

static int t_send(void *c, const unsigned char *b, int n)
{
    _uint32 st = 0, got = 0;
    (void)c;
    if (n > 65536 + 64) return -1;
    memcpy(g_bout, b, n);
    g_wout.done = 0;
    usbd_setup_bulk(g_urb_out, URB_DIR_OUT, g_bout, n);
    if (usbd_io(g_urb_out, g_pout, xfer_cb, &g_wout, USBD_TIME_INFINITY)) return -1;
    if (!xw_wait(&g_wout, 5000)) {
        aa_log("USB bulk out timeout (phone not reading)");
        usbd_abort_pipe(g_pout); xw_wait(&g_wout, 500);
        return -1;
    }
    usbd_urb_status(g_urb_out, &st, &got);
    if ((st & USBD_URB_STATUS_MASK) != USBD_STATUS_CMP) { aa_log("USB write failed: status %08x", (unsigned)st); return -1; }
    return (int)got;
}
static int fetch(void)
{
    g_win.done = 0;
    usbd_setup_bulk(g_urb_in, URB_DIR_IN | URB_SHORT_XFER_OK, g_bin, 16384);
    int rc = usbd_io(g_urb_in, g_pin, xfer_cb, &g_win, USBD_TIME_INFINITY);
    if (rc) { aa_log("USB read not accepted: %d", rc); return -1; }
    g_in_pending = 1;
    return 0;
}
static int t_recv(void *c, unsigned char *b, int n, int timeout_ms)
{
    _uint32 st = 0, got = 0;
    (void)c;
    if (g_rem_len) {
        int k = (int)g_rem_len < n ? (int)g_rem_len : n;
        memcpy(b, g_bin + g_rem_off, k); g_rem_off += k; g_rem_len -= k;
        return k;
    }
    if (!g_in_pending && fetch()) return -1;
    if (!xw_wait(&g_win, timeout_ms)) return 0;
    g_in_pending = 0;
    usbd_urb_status(g_urb_in, &st, &got);
    if ((st & USBD_URB_STATUS_MASK) != USBD_STATUS_CMP) { aa_log("USB read failed: status %08x, %u bytes", (unsigned)st, (unsigned)got); return -1; }
    if ((int)got > n) { g_rem_off = n; g_rem_len = got - n; got = n; }
    memcpy(b, g_bin, got);
    if (!g_rem_len) fetch();        /* the next piece comes in while we decode; an error shows up at the next call */
    return (int)got;
}
static void t_close(void *c)
{
    (void)c;
    if (g_in_pending && g_pin) { usbd_abort_pipe(g_pin); xw_wait(&g_win, 500); g_in_pending = 0; }
    if (g_pin) usbd_close_pipe(g_pin);
    if (g_pout) usbd_close_pipe(g_pout);
    if (g_acc) usbd_detach(g_acc);
    if (g_urb_in) usbd_free_urb(g_urb_in);
    if (g_urb_out) usbd_free_urb(g_urb_out);
    if (g_bin) usbd_free(g_bin);
    if (g_bout) usbd_free(g_bout);
    g_pin = g_pout = 0; g_acc = 0; g_urb_in = g_urb_out = 0; g_bin = g_bout = 0;
    g_rem_len = 0;
}

int aa_usb_hard;
/* the phone only (18d1:2d00/2d01), never another device */
static int reset_phone(usbd_device_instance_t *in)
{
    struct usbd_device *dev = 0; int rc;
    if (usbd_attach(g_conn, in, 0, &dev)) return -1;
    rc = usbd_reset_device(dev);
    aa_log("USB: reset of the phone's connection rc=%d", rc);
    usbd_detach(dev);
    return rc;
}

static int connect_once(void)
{
    usbd_funcs_t funcs = {_USBDI_NFUNCS, ins, rem, 0};
    usbd_device_ident_t any = {USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD,
                               USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD};
    usbd_connect_parm_t cp;
    int rc;
    if (g_conn) return 0;
    memset(&cp, 0, sizeof cp);
    cp.vusb = USB_VERSION; cp.vusbd = USBD_VERSION;
    cp.ident = &any; cp.funcs = &funcs; cp.connect_wait = USBD_CONNECT_WAIT;
    rc = usbd_connect(&cp, &g_conn);
    aa_log("USB: usbd_connect rc=%d", rc);
    if (rc) { g_conn = 0; return -1; }
    sleep(1);                     /* let io-usb report the devices already present */
    return 0;
}

int aa_usb_state(void)
{
    usbd_device_instance_t in;
    if (connect_once()) return 0;
    if (find_inst(1, &in)) return 'a';
    if (find_inst(0, &in)) return 'n';
    return 0;
}

int aa_usb_open(aa_transport_t *t, int wait_s)
{
    usbd_device_instance_t in;
    int s, switched = 0, asked = 0;
    if (connect_once()) return -1;
    for (s = 0; s < wait_s; ++s) {
        if (aa_nap(0)) return -1;
        if (aa_wifi_try(t) == 0) return 0;              /* --wifi-too: the phone called over Wi-Fi meanwhile */
        if (find_inst(1, &in)) {
            if (aa_usb_hard) { aa_usb_hard = 0; reset_phone(&in); aa_nap(3); continue; }
            if (!switched) {
                aa_log("USB: phone already in accessory mode: AOA restart sent, waiting 8 s");
                switched = aoa_switch(&in) > 0;
                asked = s - 4;
                if (switched) { aa_nap(8); continue; }
            }
            aa_nap(1);
            if (open_accessory(&in) == 0) {
                aa_log("USB: accessory %04x:%04x open", (unsigned)in.ident.vendor, (unsigned)in.ident.device);
                t->ctx = 0; t->send = t_send; t->recv = t_recv; t->close = t_close;
                aa_via_wifi = 0; return 0;
            }
            t_close(0);
            return -2;
        }
        /* ask every candidate once; devices that do not speak AOA are not asked again */
        /* after a restart the phone comes back as a normal phone, or another phone is plugged in: ask again (car, 2026-12-23) */
        while ((!switched || s - asked >= 4) && find_inst(0, &in)) {
            int ok = aoa_switch(&in) > 0;
            asked = s; if (ok) { switched = 1; aa_usb_hard = 0; }      /* it was plugged in anew: no reset needed */
            if (!ok) {
                g_rejected[in.path][in.devno] = 1;
                aa_log("USB: devno %d %04x:%04x is not an Android phone", in.devno,
                       (unsigned)in.ident.vendor, (unsigned)in.ident.device);
            }
        }
        if (s % 10 == 9) aa_log("USB: waiting for the phone (%d s)", s + 1);
        aa_nap(1);
    }
    memset(g_rejected, 0, sizeof g_rejected);        /* ask every device again next time */
    return -3;                                       /* nobody there: just wait again */
}
