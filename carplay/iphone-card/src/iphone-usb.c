/* iphone-usb SECONDS: writes down what the MMI's USB side sees. READ ONLY.
 * iphone-usb now: only lists what is plugged in at this moment and in which configuration (a new client gets that from io-usb).
 * It listens for devices that come and go, and for an Apple device it asks the standard question "describe yourself"
 * (GET_DESCRIPTOR). It never selects a configuration or interface, never resets, never sends a vendor request and never
 * opens a data pipe: Audi's own iPod driver keeps the phone to itself.
 * The serial number of an iPhone is personal: it is never asked for. */
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/usbdi.h>
#define APPLE 0x05ac
#define MAXEV 64
#define MAXCFG 4096

typedef struct { int kind; usbd_device_instance_t in; time_t t; } ev_t;     /* kind 1 = came, 2 = gone */
static ev_t q[MAXEV];
static unsigned q_in, q_out, q_lost;
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static volatile sig_atomic_t stop;
static time_t t0;
/* seconds that do not jump when the MMI sets its clock */
static time_t mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec; }
static void on_signal(int s) { (void)s; stop = 1; }

static void put(int kind, usbd_device_instance_t *in)
{
    pthread_mutex_lock(&mx);
    if (q_in - q_out < MAXEV) { ev_t *e = &q[q_in++ % MAXEV]; e->kind = kind; e->in = *in; e->t = mono(); }
    else q_lost++;
    pthread_mutex_unlock(&mx);
}
static void came(struct usbd_connection *c, usbd_device_instance_t *in) { (void)c; put(1, in); }
static void gone(struct usbd_connection *c, usbd_device_instance_t *in) { (void)c; put(2, in); }

static const char *class_name(int c, int s, int p)
{
    if (c == 0x01) return s == 1 ? "audio control" : s == 2 ? "audio stream" : "audio";
    if (c == 0x02) return s == 0x0d ? "network control, NCM" : s == 6 ? "network control, ECM" : "communication";
    if (c == 0x03) return "HID (the old iPod protocol, iAP1, runs here)";
    if (c == 0x06) return "pictures (PTP)";
    if (c == 0x08) return "storage";
    if (c == 0x09) return "hub";
    if (c == 0x0a) return "network data";
    if (c == 0xff && s == 0xfe && p == 2) return "Apple usbmux (trust, iAP2 session)";
    if (c == 0xff && s == 0xf0) return "Apple iAP2";
    if (c == 0xff && s == 0xfd) return "Apple network, old style";
    if (c == 0xff && s == 0x2a) return "Apple screen (Valeria)";
    return c == 0xff ? "vendor" : "other";
}
static void text(struct usbd_device *d, const char *what, int index)
{
    char *s;
    if (!index) return;
    s = usbd_string(d, (_uint8)index, 0);
    printf("      %s: \"%s\"\n", what, s ? s : "?");
}
static void hex(const unsigned char *b, int n)
{
    int i;
    for (i = 0; i < n; i++) printf("%s%02x%s", i % 16 ? " " : "      ", b[i], i % 16 == 15 || i == n - 1 ? "\n" : "");
}
static void explain(struct usbd_device *d, const unsigned char *b, int n)
{
    int i = 0;
    while (i + 2 <= n) {
        int l = b[i], t = b[i + 1];
        if (l < 2 || i + l > n) { printf("    broken description at byte %d\n", i); return; }
        if (t == 4 && l >= 9) {
            printf("    interface %d.%d: class %02x/%02x/%02x %s, %d endpoints\n", b[i + 2], b[i + 3], b[i + 5], b[i + 6], b[i + 7],
                   class_name(b[i + 5], b[i + 6], b[i + 7]), b[i + 4]);
            text(d, "name", b[i + 8]);
        } else if (t == 5 && l >= 7) {
            static const char *kind[4] = {"control", "isochronous", "bulk", "interrupt"};
            printf("      endpoint %02x %s %s, %d bytes\n", b[i + 2], b[i + 2] & 0x80 ? "in" : "out", kind[b[i + 3] & 3], b[i + 4] | b[i + 5] << 8);
        }
        i += l;
    }
}
static void describe(struct usbd_connection *conn, usbd_device_instance_t *in)
{
    struct usbd_device *d = 0; struct usbd_desc_node *node = 0; usbd_device_descriptor_t *dd; unsigned char *b; int i, rc;
    if ((rc = usbd_attach(conn, in, 0, &d)) != 0) { printf("    cannot look at it: %s\n", strerror(rc)); return; }
    dd = usbd_device_descriptor(d, &node);
    if (!dd) { printf("    no device description\n"); usbd_detach(d); return; }
    printf("    USB %x.%02x, class %02x/%02x/%02x, device version %x.%02x, %d configurations, serial number %s\n", dd->bcdUSB >> 8, dd->bcdUSB & 255,
           dd->bDeviceClass, dd->bDeviceSubClass, dd->bDeviceProtocol, dd->bcdDevice >> 8, dd->bcdDevice & 255, dd->bNumConfigurations,
           dd->iSerialNumber ? "there, not read" : "none");
    text(d, "maker", dd->iManufacturer); text(d, "product", dd->iProduct);
    b = usbd_alloc(MAXCFG);
    for (i = 0; b && i < dd->bNumConfigurations && i < 16 && !stop; i++) {
        int total;
        memset(b, 0, MAXCFG);
        rc = usbd_descriptor(d, 0, USB_DESC_CONFIGURATION, USB_RECIPIENT_DEVICE | USB_TYPE_STANDARD, (_uint8)i, 0, b, 9);
        total = b[2] | b[3] << 8;
        if (rc || b[1] != 2 || total < 9) { printf("  configuration no. %d: no answer (%s)\n", i, strerror(rc)); continue; }
        if (total > MAXCFG) total = MAXCFG;
        rc = usbd_descriptor(d, 0, USB_DESC_CONFIGURATION, USB_RECIPIENT_DEVICE | USB_TYPE_STANDARD, (_uint8)i, 0, b, total);
        printf("  configuration %d%s: %d interfaces, %d bytes, power byte %d%s\n", b[5], b[5] == in->config ? " (IN USE)" : "", b[4], total, b[8], rc ? ", CUT SHORT" : "");
        text(d, "name", b[6]);
        explain(d, b, total);
        printf("    bytes:\n"); hex(b, total);
        fflush(stdout);
    }
    if (b) usbd_free(b);
    usbd_detach(d);
}
static void where(struct usbd_connection *conn, usbd_device_instance_t *in)
{
    usbd_bus_topology_t tp; usbd_port_attachment_t *p;
    memset(&tp, 0, sizeof tp);
    if (in->devno >= 64 || usbd_topology_ext(conn, in->path, &tp)) return;
    p = &tp.ports[in->devno];
    printf("    connected to device %d port %d, speed %d (0 low, 1 full, 2 high)\n", p->upstream_devno, p->upstream_port, p->upstream_port_speed);
}
static int list_now(void)
{
    unsigned i;
    usleep(1500000);
    pthread_mutex_lock(&mx);
    for (i = q_out; i != q_in; i++) {
        ev_t *e = &q[i % MAXEV];
        printf("%s bus %d device %d %04x:%04x configuration %d interface %d class %02x/%02x/%02x\n", e->kind == 1 ? "THERE" : "GONE", e->in.path, e->in.devno,
               (unsigned)e->in.ident.vendor, (unsigned)e->in.ident.device, (int)e->in.config, (int)e->in.iface, (unsigned)e->in.ident.dclass,
               (unsigned)e->in.ident.subclass, (unsigned)e->in.ident.protocol);
    }
    pthread_mutex_unlock(&mx);
    return 0;
}
int main(int argc, char **argv)
{
    usbd_device_ident_t any = {USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD};
    usbd_funcs_t funcs = {_USBDI_NFUNCS, came, gone, 0};
    usbd_connect_parm_t cp; struct usbd_connection *conn; int now = argc > 1 && !strcmp(argv[1], "now"), secs = now ? 1 : argc > 1 ? atoi(argv[1]) : 0, rc; ev_t e; unsigned lost;
    static unsigned char seen[256][256], apple[256][256]; static unsigned short gen[256][256];
    if (secs < 1 || secs > 3600) { printf("iphone-usb SECONDS | now\n"); return 2; }
    signal(SIGTERM, on_signal); signal(SIGINT, on_signal); signal(SIGHUP, on_signal);
    t0 = mono();
    memset(&cp, 0, sizeof cp);
    cp.vusb = USB_VERSION; cp.vusbd = USBD_VERSION; cp.ident = &any; cp.funcs = &funcs; cp.connect_wait = USBD_CONNECT_WAIT;
    if ((rc = usbd_connect(&cp, &conn)) != 0) { printf("USB: no connection to the MMI's USB service: %s\n", strerror(rc)); return 1; }
    if (now) { rc = list_now(); fflush(stdout); usbd_disconnect(conn); return rc; }
    printf("USB: watching for %d s\n", secs); fflush(stdout);
    while (!stop && mono() - t0 < secs) {
        pthread_mutex_lock(&mx);
        e.kind = 0;
        if (q_out != q_in) e = q[q_out++ % MAXEV];
        lost = q_lost; q_lost = 0;
        pthread_mutex_unlock(&mx);
        if (lost) printf("(%u events lost)\n", lost);
        if (!e.kind) { usleep(200000); continue; }
        if (e.kind == 2) {
            if (seen[e.in.path][e.in.devno]) printf("+%ld s GONE bus %d device %d\n", (long)(e.t - t0), e.in.path, e.in.devno);
            if (apple[e.in.path][e.in.devno]) printf("APPLE DEVICE GONE\n");
            seen[e.in.path][e.in.devno] = apple[e.in.path][e.in.devno] = 0;
        } else {
            /* one call for each interface: one line each, the full description once for each time it is plugged in */
            int first = !seen[e.in.path][e.in.devno] || gen[e.in.path][e.in.devno] != e.in.generation;
            printf("+%ld s CAME bus %d device %d %04x:%04x class %02x/%02x/%02x configuration %d interface %d\n", (long)(e.t - t0), e.in.path, e.in.devno,
                   (unsigned)e.in.ident.vendor, (unsigned)e.in.ident.device, (unsigned)e.in.ident.dclass, (unsigned)e.in.ident.subclass,
                   (unsigned)e.in.ident.protocol, (int)e.in.config, (int)e.in.iface);
            seen[e.in.path][e.in.devno] = 1; gen[e.in.path][e.in.devno] = e.in.generation;
            if (first) {
                if (apple[e.in.path][e.in.devno]) printf("APPLE DEVICE GONE\n");      /* came back without a goodbye */
                apple[e.in.path][e.in.devno] = e.in.ident.vendor == APPLE;
                where(conn, &e.in);
                if (e.in.ident.vendor == APPLE) { printf("APPLE DEVICE %04x\n", (unsigned)e.in.ident.device); fflush(stdout); describe(conn, &e.in); printf("APPLE DEVICE described\n"); }
            }
        }
        if (fflush(stdout)) break;                /* the card was taken out */
    }
    printf("USB: end after %ld s\n", (long)(mono() - t0));
    fflush(stdout);
    usbd_disconnect(conn);
    return 0;
}
