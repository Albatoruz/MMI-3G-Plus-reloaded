/* A pretend QNX USB stack with one iPhone, for the PC. It copies what was SEEN in a car or read from the library itself, because an earlier
 * version shared our own wrong assumptions and let every fault through:
 *   - usbd_io() on a bulk pipe returns at once; the result exists when the callback has run. Without a callback nobody ever learns it;
 *   - usbd_endpoint_descriptor() takes the endpoint's ADDRESS, not its number;
 *   - every transfer carries the configuration and interface of the handle its pipe was opened on: they must be the endpoint's own;
 *   - after Apple's set-mode(CarPlay) (vendor 0x52) the phone comes back with one configuration more, not active.
 * FAKE_PHONE=5 (default): configuration 5 as in the tester's car: PTP 0, usbmux 1, networks 2+3 (no notification channel) and 4+5.
 * FAKE_PHONE=6: configuration 6: network 3+4, usbmux 5. The channel addresses of phone 5 are made up.
 * FAKE_DEAF=n: from each n-th transfer to the phone on, that channel answers nothing, however often it is sent, until the channel is reset (as in the
 *   tester's car with test8). Of a long one the first 512 bytes have been taken. Resetting a channel with a transfer still on it is a mistake.
 * FAKE_PICKY=1: a transfer of 65 to 512 bytes (one USB packet, as all of ours in the car) whose bytes give a certain sum (one in 97) is never answered, reset or not: only another shape helps.
 * FAKE_STALL=n: each n-th transfer to the phone stands until it is taken back.
 * The network takes nothing before its two notices were read; they come when the data setting is chosen (FAKE_LATE=1: only the second time).
 * FAKE_NO_SWITCH=1: the phone ignores the request. FAKE_REPLUG=1: only the second time, after it was taken out and put in again. */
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
int fake_selects, fake_alt, fake_iface;                     /* what the driver did */

static usbd_device_descriptor_t DD = {18, 1, 0x0200, 0, 0, 0, 64, 0x05ac, 0x12a8, 0x1402, 1, 2, 0, 4};

#define IF(ifn, alt, eps, cls, sub, pr) 9,4,(ifn),(alt),(eps),(cls),(sub),(pr),0
#define EP(adr, type, mps) 7,5,(adr),(type),(mps) & 255,(mps) >> 8,0
#define MUX(n, in, out) IF(n, 0, 2, 0xff, 0xfe, 2), EP(in, 2, 512), EP(out, 2, 512)
#define UNION(c, d) 5,0x24,6,(c),(d)
#define DATA(n, in, out) IF(n, 0, 0, 0x0a, 0, 1), IF(n, 1, 2, 0x0a, 0, 1), EP(in, 2, 512), EP(out, 2, 512)
#define PTP IF(0, 0, 3, 6, 1, 1), EP(0x02, 2, 512), EP(0x81, 2, 512), EP(0x83, 3, 64)
static const unsigned char C1[] = { PTP }, C2[] = { IF(0, 0, 0, 1, 1, 0) }, C3[] = { PTP, MUX(1, 0x85, 0x04) },
    C4[] = { PTP, MUX(1, 0x85, 0x04), IF(2, 0, 0, 0xff, 0xfd, 1), IF(2, 1, 2, 0xff, 0xfd, 1), EP(0x86, 2, 512), EP(0x05, 2, 512) },
    P5[] = { PTP, MUX(1, 0x85, 0x04), IF(2, 0, 0, 2, 0x0d, 0), UNION(2, 3), DATA(3, 0x86, 0x05), IF(4, 0, 1, 2, 0x0d, 0), UNION(4, 5), EP(0x87, 3, 16), DATA(5, 0x88, 0x06) },
    P6[] = { IF(3, 0, 1, 2, 0x0d, 0), UNION(3, 4), EP(0x87, 3, 16), DATA(4, 0x88, 0x06), MUX(5, 0x85, 0x04) };
static const struct { const unsigned char *b; int n; } CFG[7] = { {0,0}, {C1, sizeof C1}, {C2, sizeof C2}, {C3, sizeof C3}, {C4, sizeof C4}, {P5, sizeof P5}, {P6, sizeof P6} };
static int phone(void) { const char *p = getenv("FAKE_PHONE"); return p && *p == '6' ? 6 : 5; }
/* configuration number of list place i: phone 6 has an empty one between (its number 5) */
static int build_cfg(int i, unsigned char *b)
{
    int c = i + 1, n = 9; const unsigned char *s = c == 5 && phone() == 6 ? C1 : CFG[c].b; int l = c == 5 && phone() == 6 ? (int)sizeof C1 : CFG[c].n;
    memcpy(b + n, s, (size_t)l); n += l;
    b[0] = 9; b[1] = 2; b[2] = n & 0xff; b[3] = n >> 8; b[4] = 0; b[5] = c; b[6] = 0; b[7] = 0xc0; b[8] = 250;
    return n;
}
/* the endpoint of an address in the active configuration: its interface and setting; 0 = none such */
static int owner(int addr, int *ifn, int *alt)
{
    unsigned char b[512]; int n, i, f = -1, a = 0;
    if (g_active < 1) return 0;
    n = build_cfg(g_active - 1, b);
    for (i = 0; i < n; i += b[i]) { if (b[i + 1] == 4) { f = b[i + 2]; a = b[i + 3]; } if (b[i + 1] == 5 && b[i + 2] == addr) { *ifn = f; *alt = a; return 1; } }
    return 0;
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
    if (getenv("FAKE_REPLUG")) {                /* the first switch gets lost; six seconds later it is taken out and put in again */
        while (!g_switched && !g_stop) usleep(5000);
        g_switched = 0; for (int i = 0; i < 120 && !g_stop; i++) usleep(50000);
        removal(); insert(1);
    }
    if (getenv("FAKE_NO_SWITCH"))
        return 0;
    while (!g_switched && !g_stop)
        usleep(5000);
    if (g_stop)
        return 0;
    usleep(30000);                              /* the phone re-enumerates */
    removal();
    g_active = 0; DD.bNumConfigurations = (_uint8)phone();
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
struct hand { _uint32 config, iface, alt; int used; } H[16];
int fake_handles;
int usbd_attach(struct usbd_connection *c, usbd_device_instance_t *in, size_t n, struct usbd_device **d)
{
    int i; (void)c; (void)n; if (in->ident.vendor != 0x05ac) return ENODEV;
    for (i = 0; i < 16 && H[i].used; i++) ;
    if (i == 16) return ENOMEM;
    H[i].used = 1; H[i].config = in->config; H[i].iface = in->iface; H[i].alt = in->alternate; fake_handles++; *d = (struct usbd_device *)&H[i]; return 0;
}
int usbd_detach(struct usbd_device *d) { ((struct hand *)d)->used = 0; fake_handles--; return 0; }
usbd_device_descriptor_t *usbd_device_descriptor(struct usbd_device *d, struct usbd_desc_node **n)
{ (void)d; if (n) *n = 0; return &DD; }
int usbd_descriptor(struct usbd_device *d, int set, _uint8 type, _uint16 rt, _uint8 i, _uint16 l,
                    _uint8 *b, size_t n)
{
    unsigned char t[512]; int k;
    (void)d; (void)rt; (void)l;
    if (set || type != USB_DESC_CONFIGURATION || i >= DD.bNumConfigurations)
        return -1;
    k = build_cfg(i, t);
    memcpy(b, t, (size_t)k < n ? (size_t)k : n);
    return 0;
}

struct fake_pipe { struct hand *h; int addr; };
struct fake_urb { _uint16 request, index, len; void *addr; _uint32 status, got, flags, blen; void (*cb)(struct usbd_urb *, struct usbd_pipe *, void *); void *arg; struct fake_pipe *p; int seen, stand; };
int fake_stalls, fake_resets, fake_wrong;
static struct { int deaf, part, had; unsigned char b[16384]; } CH[2];             /* 1 = usbmux, 0 = network */
static pthread_mutex_t BM = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t BC = PTHREAD_COND_INITIALIZER;
static int g_chosen, g_notes, g_read;
int usbd_select_config(struct usbd_device *d, _uint8 c) { fake_selects++; g_active = c; ((struct hand *)d)->config = c; return 0; }
int usbd_select_interface(struct usbd_device *d, _uint8 i, _uint8 a)
{ struct hand *h = (struct hand *)d; if ((int)h->config != g_active) return EINVAL; h->iface = i; h->alt = a; fake_iface = i; fake_alt = a;
  if (a == 1) { pthread_mutex_lock(&BM); if (++g_chosen == (getenv("FAKE_LATE") ? 2 : 1)) g_notes = 2; pthread_cond_signal(&BC); pthread_mutex_unlock(&BM); } return 0; }
int usbd_open_pipe(struct usbd_device *d, usbd_descriptors_t *desc, struct usbd_pipe **p)
{
    const unsigned char *b = (const unsigned char *)desc; struct fake_pipe *q;
    if (b[1] != 1 && b[1] != 5) return EINVAL;
    q = calloc(1, sizeof *q); q->h = (struct hand *)d; q->addr = b[1] == 1 ? 0 : b[2]; *p = (struct usbd_pipe *)q; return 0;
}
int usbd_close_pipe(struct usbd_pipe *p) { free(p); return 0; }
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
int usbd_setup_bulk(struct usbd_urb *u, _uint32 flags, void *addr, _uint32 len)
{ struct fake_urb *f = (struct fake_urb *)u; f->request = 0; f->flags = flags; f->addr = addr; f->blen = len; return 0; }

int usbd_setup_interrupt(struct usbd_urb *u, _uint32 flags, void *addr, _uint32 len) { return usbd_setup_bulk(u, flags, addr, len); }

/* bulk: what goes out on a channel comes back on its partner. One thread finishes the transfers, later. */
static struct { unsigned char b[64][16384]; int n[64]; unsigned in, out; } Q[2];
static struct fake_urb *W[8]; static pthread_t WT; static int wt;
static int finish(struct fake_urb *f)                      /* 1 = done now */
{
    int q = f->p->addr == 0x85 || f->p->addr == 0x04;
    if (f->status) return 1;                               /* taken back or refused */
    if (f->p->addr == 0x87) {                              /* the notices: connected, then the speed */
        static const unsigned char N[2][16] = { { 0xa1, 0, 1 }, { 0xa1, 0x2a, 0, 0, 0, 0, 8, 0, 0, 0x65, 0xcd, 0x1d, 0, 0x65, 0xcd, 0x1d } };
        if (!g_notes) return 0;
        f->got = g_read ? 16 : 8; memcpy(f->addr, N[g_read], f->got); g_read++; g_notes--; f->status = USBD_STATUS_CMP; return 1;
    }
    if (!q && g_read < 2) return 0;
    if (f->flags & URB_DIR_OUT) { static int k; const char *e = getenv("FAKE_STALL"); if (f->stand) return 0; if (e && !f->seen) { f->seen = 1; if (++k % atoi(e) == 0) { f->stand = 1; fake_stalls++; return 0; } } if (Q[q].in - Q[q].out == 64) return 0;
        if (CH[q].deaf) return 0;
        if (getenv("FAKE_PICKY") && f->blen > 64 && f->blen <= 512) {
            const unsigned char *x = f->addr; unsigned o, i, sum;
            for (o = 0; o < f->blen; o += 512) {
                for (i = o, sum = 0; i < f->blen && i < o + 512; i++) sum = sum * 31 + x[i];
                if (sum % 97 == 0 && (f->blen - o > 64)) { CH[q].deaf = 1; if (o) { memcpy(CH[q].b + CH[q].part, x, o); CH[q].part += (int)o; } return 0; }
            }
        }
        { static int d; const char *z = getenv("FAKE_DEAF"); if (z && ++d % atoi(z) == 0) { CH[q].deaf = 1; if (f->blen > 512) { memcpy(CH[q].b, f->addr, 512); CH[q].part = 512; } return 0; } }
        memcpy(Q[q].b[Q[q].in % 64], CH[q].b, (size_t)CH[q].part); memcpy(Q[q].b[Q[q].in % 64] + CH[q].part, f->addr, f->blen);
        Q[q].n[Q[q].in++ % 64] = CH[q].part + (int)f->blen; CH[q].part = CH[q].had = 0; f->got = f->blen; }
    else { if (Q[q].in == Q[q].out) return 0; f->got = (_uint32)Q[q].n[Q[q].out % 64]; memcpy(f->addr, Q[q].b[Q[q].out++ % 64], f->got); }
    f->status = USBD_STATUS_CMP; return 1;
}
static void *worker(void *x)
{
    int i; (void)x; pthread_mutex_lock(&BM);
    for (;;) {
        int any = 0;
        for (i = 0; i < 8; i++) if (W[i] && finish(W[i])) {
            struct fake_urb *f = W[i]; W[i] = 0; any = 1; pthread_mutex_unlock(&BM);
            if (f->cb) f->cb((struct usbd_urb *)f, (struct usbd_pipe *)f->p, f->arg);
            pthread_mutex_lock(&BM);
        }
        if (!any) pthread_cond_wait(&BC, &BM);
    }
    return 0;
}
int usbd_abort_pipe(struct usbd_pipe *p)
{ int i; pthread_mutex_lock(&BM); for (i = 0; i < 8; i++) if (W[i] && (struct usbd_pipe *)W[i]->p == p) W[i]->status = USBD_STATUS_ABORTED; pthread_cond_signal(&BC); pthread_mutex_unlock(&BM); return 0; }
int usbd_reset_pipe(struct usbd_pipe *p)
{
    int i, q = ((struct fake_pipe *)p)->addr; pthread_mutex_lock(&BM);
    for (i = 0; i < 8; i++) if (W[i] && (struct usbd_pipe *)W[i]->p == p) fake_wrong++;
    if (q < 0x80) { CH[q == 0x04].deaf = 0; CH[q == 0x04].had = CH[q == 0x04].part; fake_resets++; }
    pthread_mutex_unlock(&BM); return 0;
}
int cp_ehci_deaf(int ep, unsigned *left)
{
    int i, q = ep == 4, r = 0; pthread_mutex_lock(&BM);
    for (i = 0; i < 8; i++) if (W[i] && W[i]->p->addr == ep && CH[q].deaf) { *left = W[i]->blen - (unsigned)(getenv("FAKE_PICKY") ? CH[q].part - CH[q].had : CH[q].part); r = 1; }
    pthread_mutex_unlock(&BM); return r;
}
int usbd_io(struct usbd_urb *u, struct usbd_pipe *p,
            void (*cb)(struct usbd_urb *, struct usbd_pipe *, void *), void *h, _uint32 to)
{
    struct fake_urb *f = (struct fake_urb *)u; int i, ifn, alt; (void)to;
    f->p = (struct fake_pipe *)p; f->cb = cb; f->arg = h; f->got = 0; f->status = 0; f->seen = f->stand = 0;
    if (!f->p->addr) {                              /* endpoint 0: the library waits */
        if (f->request == 0x52) {                   /* set-mode: trigger re-enumeration */
            if (f->addr && f->len) ((unsigned char *)f->addr)[0] = 0x00;
            f->got = f->len; g_switched = 1;
        }
        f->status = USBD_STATUS_CMP; return 0;
    }
    if (!owner(f->p->addr, &ifn, &alt) || (int)f->p->h->config != g_active || (int)f->p->h->iface != ifn || (int)f->p->h->alt != alt) f->status = USBD_STATUS_CMP_ERR | 5;
    pthread_mutex_lock(&BM);
    if (!wt) wt = !pthread_create(&WT, 0, worker, 0);
    for (i = 0; i < 8 && W[i]; i++) ;
    if (i == 8) { pthread_mutex_unlock(&BM); return EAGAIN; }
    W[i] = f; pthread_cond_signal(&BC); pthread_mutex_unlock(&BM);
    return 0;                                       /* and the caller knows nothing yet */
}
int usbd_urb_status(struct usbd_urb *u, _uint32 *st, _uint32 *len)
{ struct fake_urb *f = (struct fake_urb *)u; if (st) *st = f->status; if (len) *len = f->got; return 0; }
void *usbd_alloc(size_t n) { return malloc(n); }
void usbd_free(void *p) { free(p); }
