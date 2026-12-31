/*
 * CarPlay wired USB bring-up on QNX (io-usb / libusbdi). Reuses the same async usbd_* stack
 * as Android Auto's usb_qnx.c and the iPhone log card: listen for devices, attach, read the
 * configuration descriptors, send Apple's set-mode(CarPlay) vendor request on the control
 * pipe, then confirm the phone re-enumerates with the usbmux interface and select that
 * configuration. Builds for the MMI (SH4) against the real <sys/usbdi.h>, and on the PC
 * against the fake in test/ for an offline check.
 *
 * This is step 1 of the chain in docs/CARPLAY.md. It does NOT yet open usbmux, do the
 * "Trust this computer" pairing, iAP2 or AirPlay. On the MMI, Audi's own iPod driver tries to
 * grab the phone at the same time; keeping it off the phone is handled where this runs (a
 * later card), not here.
 */
#include "cp_usb.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#include <sys/usbdi.h>

#define MAXEV 32
#define CFGBUF 4096

struct ev { int kind; usbd_device_instance_t in; };   /* kind 1 = inserted, 2 = removed */

struct cp_usb {
    const struct cp_usb_cb *cb;
    void *ctx;
    struct usbd_connection *conn;
    struct usbd_device *dev;       /* the attached CarPlay device, once ready */
    usbd_device_instance_t in;     /* and where it is */
    pthread_mutex_t mx;
    struct ev q[MAXEV];
    unsigned qin, qout;
    long long switched;            /* when set-mode was sent, 0 = not yet */
    enum cp_usb_state st;
};

static struct cp_usb *g;           /* usbd callbacks carry no user pointer: one driver at a time */

struct usbd_device *cp_usb_device(struct cp_usb *u) { return u ? u->dev : 0; }

static long long mono_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void cp_log(struct cp_usb *u, const char *fmt, ...)
{
    char line[256];
    va_list ap;
    if (!u->cb || !u->cb->log)
        return;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    u->cb->log(u->ctx, line);
}

struct usbd_device *cp_usb_attach_iface(struct cp_usb *u, int configuration, int iface)
{
    struct usbd_device *d = 0; usbd_device_instance_t in; int rc;
    if (!u || !u->dev) return 0;
    in = u->in; in.config = (_uint32)configuration; in.iface = (_uint32)iface; in.alternate = 0;
    rc = usbd_attach(u->conn, &in, 0, &d);
    if (rc || !d) {      /* second best: the shared one */
        cp_log(u, "no handle of its own for interface %d (code %d), using the first one", iface, rc);
        rc = usbd_select_interface(u->dev, (_uint8)iface, 0); if (rc) cp_log(u, "interface %d not taken, code %d", iface, rc);
        return u->dev;
    }
    cp_log(u, "handle for interface %d: configuration %d, interface %d, setting %d", iface, (int)in.config, (int)in.iface, (int)in.alternate);
    return d;
}
void cp_usb_detach(struct usbd_device *d) { if (d && !(g && g->dev == d)) usbd_detach(d); }

static void set_state(struct cp_usb *u, enum cp_usb_state s)
{
    u->st = s;
    if (u->cb && u->cb->state)
        u->cb->state(u->ctx, s);
}

static void push(int kind, usbd_device_instance_t *in)
{
    struct cp_usb *u = g;
    if (!u || in->ident.vendor != CP_APPLE_VID)
    {                              /* only Apple devices concern us; the others help to tell a cable that carries no data */
        if (u && kind == 1 && !in->iface) cp_log(u, "another USB device: %04x:%04x on bus %d", (unsigned)in->ident.vendor, (unsigned)in->ident.device, in->path);
        return;
    }
    pthread_mutex_lock(&u->mx);
    if (u->qin - u->qout < MAXEV) {
        u->q[u->qin % MAXEV].kind = kind;
        u->q[u->qin % MAXEV].in = *in;
        u->qin++;
    }
    pthread_mutex_unlock(&u->mx);
}

static void on_ins(struct usbd_connection *c, usbd_device_instance_t *in) { (void)c; push(1, in); }
static void on_rem(struct usbd_connection *c, usbd_device_instance_t *in) { (void)c; push(2, in); }

static int pop(struct cp_usb *u, struct ev *out)
{
    int got = 0;
    pthread_mutex_lock(&u->mx);
    if (u->qin != u->qout) {
        *out = u->q[u->qout % MAXEV];
        u->qout++;
        got = 1;
    }
    pthread_mutex_unlock(&u->mx);
    return got;
}

/* Reads configuration descriptor number cfgindex and looks for the CarPlay interfaces.
 * Fills *cfgnum with the configuration's bConfigurationValue. Returns 1 if usbmux is present. */
static int scan_config(struct usbd_device *dev, int cfgindex, int *cfgnum, struct cp_usb_result *r)
{
    unsigned char *b = usbd_alloc(CFGBUF);
    int total, i, has_mux = 0;
    if (!b)
        return 0;
    memset(b, 0, CFGBUF);
    if (usbd_descriptor(dev, 0, USB_DESC_CONFIGURATION, USB_RECIPIENT_DEVICE | USB_TYPE_STANDARD,
                        (_uint8)cfgindex, 0, b, 9) || b[1] != 2) {
        usbd_free(b);
        return 0;
    }
    total = b[2] | b[3] << 8;
    if (total < 9) { usbd_free(b); return 0; }
    if (total > CFGBUF) total = CFGBUF;
    usbd_descriptor(dev, 0, USB_DESC_CONFIGURATION, USB_RECIPIENT_DEVICE | USB_TYPE_STANDARD,
                    (_uint8)cfgindex, 0, b, total);
    *cfgnum = b[5];
    {
        /* A phone can offer several networks (seen in a car: control 2 + data 3 and control 4 + data 5). They must not be mixed up: a data
         * interface belongs to the control interface before it, or to the one its union descriptor names. Of several we take the one with a
         * notification channel, that is the ordinary network; the other is for Apple's own services. */
        struct { int ctl, data, alt, notify; unsigned char in[8], out[8], note[8]; } n[4]; int nn = 0, cur = -1, ifn = -1, alt = 0, cls = 0, sub = 0, best = -1, k;
        memset(n, 0, sizeof n);
        for (i = 0; i + 2 <= total; ) {
            int l = b[i], t = b[i + 1];
            if (l < 2 || i + l > total)
                break;
            if (t == 4 && l >= 9) {                 /* interface */
                int proto = b[i + 7];
                ifn = b[i + 2]; alt = b[i + 3]; cls = b[i + 5]; sub = b[i + 6];
                if (cls == CP_IF_USBMUX_CLASS && sub == CP_IF_USBMUX_SUB && proto == CP_IF_USBMUX_PROTO) {
                    has_mux = 1; r->usbmux_iface = ifn;
                } else if (cls == CP_IF_NCM_CLASS && sub == CP_IF_NCM_SUB) {
                    if ((cur < 0 || n[cur].ctl != ifn) && nn < 4) { cur = nn++; n[cur].ctl = ifn; n[cur].data = ifn + 1; }
                } else if (cls == CP_IF_APPLENET_CLASS && sub == CP_IF_APPLENET_SUB && !nn) {
                    r->net_iface = ifn; r->net_class = cls; r->net_sub = sub; r->net_proto = proto;
                }
            } else if (t == 0x24 && l >= 5 && b[i + 2] == 6 && cur >= 0 && n[cur].ctl == ifn) {      /* union: control, data */
                n[cur].data = b[i + 4];
            } else if (t == 5 && l >= 7) {          /* channel */
                int in = b[i + 2] & 0x80, bulk = (b[i + 3] & 3) == 2;
                if (bulk && cls == CP_IF_USBMUX_CLASS && sub == CP_IF_USBMUX_SUB && !alt) memcpy(in ? r->mux_in : r->mux_out, b + i, 7);
                if (!bulk && cls == CP_IF_NCM_CLASS && cur >= 0 && n[cur].ctl == ifn && in) { n[cur].notify = 1; memcpy(n[cur].note, b + i, 7); }
                if (bulk && cls == 0x0a) for (k = 0; k < nn; k++) if (n[k].data == ifn) { memcpy(in ? n[k].in : n[k].out, b + i, 7); n[k].alt = alt; }
            }
            i += l;
        }
        for (k = 0; k < nn; k++) if (n[k].in[0] && n[k].out[0] && (best < 0 || n[k].notify > n[best].notify)) best = k;
        if (nn && best < 0) best = 0;
        if (best >= 0) {
            r->net_iface = n[best].ctl; r->net_class = CP_IF_NCM_CLASS; r->net_sub = CP_IF_NCM_SUB; r->net_proto = 0;
            r->net_data = n[best].data; r->net_alt = n[best].alt; r->net_notify = n[best].notify;
            memcpy(r->net_in, n[best].in, 8); memcpy(r->net_out, n[best].out, 8); memcpy(r->net_note, n[best].note, 8);
        }
        r->networks = nn;
    }
    usbd_free(b);
    return has_mux;
}

/* Looks through every configuration for the CarPlay one: usbmux AND CDC-NCM in the same configuration.
 * The phone comes back from the switch without it being active; the host has to select it (seen in a car:
 * configuration 6). Before the switch a phone also offers usbmux, but only beside Apple's older network
 * interface (ff/fd), so that does not count. Returns 1 if found. */
static int find_carplay(struct cp_usb *u, struct usbd_device *dev, struct cp_usb_result *r)
{
    struct usbd_desc_node *node = 0;
    usbd_device_descriptor_t *dd = usbd_device_descriptor(dev, &node);
    int i;
    if (!dd)
        return 0;
    for (i = 0; i < dd->bNumConfigurations && i < 16; i++) {
        struct cp_usb_result tmp; int cfgnum = -1, mux;
        memset(&tmp, 0, sizeof tmp); tmp.configuration = tmp.usbmux_iface = tmp.net_iface = -1;
        mux = scan_config(dev, i, &cfgnum, &tmp);
        cp_log(u, "  configuration %d: usbmux %d, network %d (%02x/%02x)", cfgnum, tmp.usbmux_iface, tmp.net_iface, tmp.net_class, tmp.net_sub);
        if (mux && tmp.net_class == CP_IF_NCM_CLASS && tmp.net_sub == CP_IF_NCM_SUB) {
            *r = tmp; r->configuration = cfgnum; return 1;
        }
    }
    return 0;
}

/* Sends Apple's set-mode(CarPlay) on the default control pipe. The phone re-enumerates. */
static int send_set_mode(struct cp_usb *u, struct usbd_device *dev)
{
    struct usbd_desc_node *node = 0;
    usbd_device_descriptor_t *dd = usbd_device_descriptor(dev, &node);
    struct usbd_pipe *p = 0;
    struct usbd_urb *urb;
    unsigned char *b;
    _uint32 st = 0, got = 0;
    int rc;
    if (!dd || usbd_open_pipe(dev, (usbd_descriptors_t *)dd, &p) != 0)
        return -1;
    urb = usbd_alloc_urb(0);
    b = usbd_alloc(1);
    if (!urb || !b) {
        if (b) usbd_free(b);
        if (urb) usbd_free_urb(urb);
        usbd_close_pipe(p);
        return -1;
    }
    usbd_setup_vendor(urb, URB_DIR_IN | URB_SHORT_XFER_OK, CP_REQ_SET_MODE,
                      USB_TYPE_VENDOR | USB_RECIPIENT_DEVICE, 0, CP_MODE_CARPLAY, b, 1);
    rc = usbd_io(urb, p, 0, 0, 2000);
    usbd_urb_status(urb, &st, &got);
    cp_log(u, "set-mode(CarPlay) sent: rc %d, reply %u byte(s)", rc, got);
    usbd_free(b);
    usbd_free_urb(urb);
    usbd_close_pipe(p);
    return rc;
}

struct cp_usb *cp_usb_open(const struct cp_usb_cb *cb, void *ctx)
{
    static usbd_funcs_t funcs = { _USBDI_NFUNCS, on_ins, on_rem, 0 };
    static usbd_device_ident_t any = { USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD };
    usbd_connect_parm_t parm;
    struct cp_usb *u = calloc(1, sizeof *u);
    if (!u)
        return NULL;
    u->cb = cb;
    u->ctx = ctx;
    pthread_mutex_init(&u->mx, 0);
    u->st = CP_USB_IDLE;
    g = u;
    memset(&parm, 0, sizeof parm);
    parm.vusb = USB_VERSION;
    parm.vusbd = USBD_VERSION;
    parm.ident = &any;
    parm.funcs = &funcs;
    parm.connect_wait = USBD_CONNECT_WAIT;
    parm.evtprio = 20;      /* the thread that brings "transfer done". Else it gets ours (8), Audi's programs run at 10: when they are busy the news
                             * comes seconds late, once not within 2 s (test8 run 2). It only stores and wakes. */
    if (usbd_connect(&parm, &u->conn) != 0) {
        g = NULL;
        pthread_mutex_destroy(&u->mx);
        free(u);
        return NULL;
    }
    return u;
}

enum cp_usb_state cp_usb_bring_up(struct cp_usb *u, int timeout_ms, struct cp_usb_result *res)
{
    long long end = mono_ms() + timeout_ms, tell = mono_ms() + 30000;
    struct cp_usb_result r;
    memset(&r, 0, sizeof r); r.configuration = r.usbmux_iface = r.net_iface = -1;
    set_state(u, CP_USB_IDLE);
    while (mono_ms() < end && u->st != CP_USB_CARPLAY_READY) {
        struct ev e;
        struct usbd_device *dev = 0;
        if (!pop(u, &e)) {
            if (mono_ms() >= tell) { cp_log(u, u->switched ? "waiting for the iPhone to come back in CarPlay mode" : "no iPhone on USB so far (%d s left)", (int)((end - mono_ms()) / 1000)); tell += 30000; }
            usleep(5000);
            continue;
        }
        if (e.kind != 1)                 /* removal: expected across the re-enumeration */
            continue;
        if (usbd_attach(u->conn, &e.in, 0, &dev) != 0 || !dev) {
            cp_log(u, "could not attach to the iPhone");
            continue;
        }
        if (find_carplay(u, dev, &r)) {
            int rc = usbd_select_config(dev, (_uint8)r.configuration);   /* once, here: a second select would drop open pipes */
            if (rc != 0) {
                cp_log(u, "could not select configuration %d (%d)", r.configuration, rc);
                usbd_detach(dev);
                continue;
            }
            u->dev = dev; u->in = e.in;             /* keep it attached for the next step */
            *res = r;
            cp_log(u, "CarPlay configuration %d active: usbmux iface %d, net iface %d (class %02x/%02x/%02x)",
                 r.configuration, r.usbmux_iface, r.net_iface, r.net_class, r.net_sub, r.net_proto);
            cp_log(u, "channels: usbmux in %02x out %02x (%d bytes); networks %d, taken: data iface %d setting %d, in %02x out %02x, notification channel %s", r.mux_in[2], r.mux_out[2],
                   r.mux_in[4] | r.mux_in[5] << 8, r.networks, r.net_data, r.net_alt, r.net_in[2], r.net_out[2], r.net_notify ? "yes" : "no");
            set_state(u, CP_USB_CARPLAY_READY);
            break;
        }
        if (!u->switched || mono_ms() - u->switched > 5000) {      /* later than that: unplugged and plugged in again */
            set_state(u, CP_USB_IPHONE_SEEN);
            cp_log(u, "iPhone seen (configuration %d), switching to CarPlay", (int)e.in.config);
            send_set_mode(u, dev);
            u->switched = mono_ms();
            set_state(u, CP_USB_SWITCH_SENT);
        } else {
            cp_log(u, "the iPhone is back (configuration %d) but offers no CarPlay configuration yet; waiting", (int)e.in.config);
        }
        usbd_detach(dev);            /* the phone re-enumerates; re-attach on the next event */
    }
    if (u->st != CP_USB_CARPLAY_READY)
        set_state(u, CP_USB_ERROR);
    return u->st;
}

void cp_usb_close(struct cp_usb *u)
{
    if (!u)
        return;
    if (u->dev)
        usbd_detach(u->dev);
    if (u->conn)
        usbd_disconnect(u->conn);
    pthread_mutex_destroy(&u->mx);
    if (g == u)
        g = NULL;
    free(u);
}
