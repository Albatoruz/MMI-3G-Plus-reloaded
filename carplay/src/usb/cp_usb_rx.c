/* See cp_usb_rx.h. Our own code. */
#include "../net/cp_thread.h"
#include "cp_usb_rx.h"
#include "../cp_note.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/usbdi.h>

#define XFER 16384
#define RING (256 * 1024)

/* ---- one transfer: start it, wait for the callback ---- */
struct wait { pthread_mutex_t m; pthread_cond_t c; int done; };
static void on_done(struct usbd_urb *u, struct usbd_pipe *p, void *h)
{ struct wait *w = h; (void)u; (void)p; pthread_mutex_lock(&w->m); w->done = 1; pthread_cond_broadcast(&w->c); pthread_mutex_unlock(&w->m); }
static void wait_init(struct wait *w) { pthread_mutex_init(&w->m, 0); pthread_cond_init(&w->c, 0); w->done = 0; }
static int wait_for(struct wait *w, int ms)                    /* ms < 0: as long as it takes; 1 = done */
{
    struct timespec t; int r = 0;
    clock_gettime(CLOCK_REALTIME, &t); if (ms > 0) { t.tv_sec += ms / 1000; t.tv_nsec += (long)(ms % 1000) * 1000000; }
    if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; }
    pthread_mutex_lock(&w->m);
    while (!w->done && !r) r = ms < 0 ? pthread_cond_wait(&w->c, &w->m) : pthread_cond_timedwait(&w->c, &w->m, &t);
    r = w->done; pthread_mutex_unlock(&w->m); return r;
}
/* 0 = done well; -1 = failed; -2 = took too long and was taken back; -3 = took too long and cannot be taken back (never use u again). *st is the library's status word (0 = not even accepted). */
/* the network is looked at sooner: there a double does no harm, TCP drops it */
#define LOOK_NET 80
#define LOOK 200      /* ms after which a standing one is first looked at. A normal one takes 1 to 13 ms; with 20 here (test10) five times as many were reset as stood in test9 */
/* deaf (sending only, else 0): set when the phone answered nothing to the data; ep = its channel, *left = bytes it has not taken */
static int transfer(struct usbd_urb *u, struct usbd_pipe *p, _uint32 dir, void *b, size_t n, int ms, struct wait *w, _uint32 *st, _uint32 *got, int ep, int look, int *deaf, unsigned *left)
{
    int rc; *st = *got = 0; w->done = 0;
    usbd_setup_bulk(u, dir, b, (_uint32)n);
    rc = usbd_io(u, p, on_done, w, USBD_TIME_INFINITY);
    if (rc) { cp_note("USB: a transfer was not accepted, code %d", rc); return -1; }
    if (!deaf) { if (wait_for(w, ms)) goto done; }
    else {                                                     /* look after 200 ms, then 400 ... more */
        int spent = 0, step = look;
        for (;;) {
            if (wait_for(w, step)) goto done;
            spent += step;
            if ((*deaf = cp_ehci_deaf(ep, left)) != 0) break;    /* before taking it back: after that the chip shows something else */
            if (spent >= ms) { static int looks; if (looks++ < 3) cp_ehci_look("a transfer to the phone stands"); break; }
            step *= 2; if (step > ms - spent) step = ms - spent > 0 ? ms - spent : 1;
        }
    }
    usbd_abort_pipe(p);
    if (!wait_for(w, 10000)) { cp_note("USB: a transfer cannot be taken back"); return -3; }
    usbd_urb_status(u, st, got); return -2;
done:
    usbd_urb_status(u, st, got);
    return (*st & USBD_URB_STATUS_MASK) == USBD_STATUS_CMP ? 0 : -1;
}

/* ---- receiving ---- */
struct cp_usb_rx {
    struct usbd_pipe *in; struct usbd_urb *urb; unsigned char *b; struct wait w;
    pthread_t th; pthread_mutex_t mx; pthread_cond_t cv;
    volatile int stop, ended; int dead; size_t head, have; uint8_t ring[RING];
};

static void *receive(void *x)
{
    struct cp_usb_rx *r = x; int bad = 0;
    for (;;) {
        _uint32 st, got; int rc; size_t i, at; struct timespec w = { 0, 5000000 }, again = { 0, 50000000 };
        if (r->stop) return 0;
        rc = transfer(r->urb, r->in, URB_DIR_IN | URB_SHORT_XFER_OK, r->b, XFER, -1, &r->w, &st, &got, 0, 0, 0, 0);
        pthread_mutex_lock(&r->mx);
        if (r->stop) break;
        if (rc) {
            cp_note("USB: receiving failed, status %08x (%d)", (unsigned)st, bad + 1);
            if (++bad >= 5) { cp_note("USB: receiving given up: unplugged?"); r->dead = 1; pthread_cond_signal(&r->cv); break; }
            pthread_mutex_unlock(&r->mx); usbd_reset_pipe(r->in); nanosleep(&again, 0); continue;
        }
        bad = 0; if (got > XFER) got = XFER;
        while (got && r->have + got > RING && !r->stop) {      /* nobody reads: hold the phone back, lose nothing */
            pthread_mutex_unlock(&r->mx); nanosleep(&w, 0); pthread_mutex_lock(&r->mx);
        }
        if (r->stop) break;
        at = (r->head + r->have) % RING;
        for (i = 0; i < got; ) { size_t n = got - i; if (n > RING - at) n = RING - at; memcpy(r->ring + at, r->b + i, n); i += n; at = 0; }
        r->have += got;
        if (got) pthread_cond_signal(&r->cv);
        pthread_mutex_unlock(&r->mx);
    }
    pthread_mutex_unlock(&r->mx);
    return 0;
}

static void *reader(void *x) { struct cp_usb_rx *r = x; cp_thread("USB"); receive(r); r->ended = 1; return 0; }

struct cp_usb_rx *cp_usb_rx_start(struct usbd_pipe *in)
{
    struct cp_usb_rx *r = calloc(1, sizeof *r);
    if (!r) return 0;
    r->in = in; r->urb = usbd_alloc_urb(0); r->b = usbd_alloc(XFER); wait_init(&r->w);
    pthread_mutex_init(&r->mx, 0); pthread_cond_init(&r->cv, 0);
    if (r->urb && r->b && pthread_create(&r->th, 0, reader, r) == 0) return r;
    if (r->b) usbd_free(r->b);
    if (r->urb) usbd_free_urb(r->urb);
    free(r);
    return 0;
}

int cp_usb_rx_read(struct cp_usb_rx *r, uint8_t *buf, size_t max, int ms)
{
    struct timespec t; size_t n = 0, k; int ret;
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_sec += ms / 1000; t.tv_nsec += (long)(ms % 1000) * 1000000;
    if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; }
    pthread_mutex_lock(&r->mx);
    while (!r->have && !r->dead && ms > 0 && pthread_cond_timedwait(&r->cv, &r->mx, &t) == 0) ;
    while (n < max && r->have) {
        k = RING - r->head; if (k > r->have) k = r->have; if (k > max - n) k = max - n;
        memcpy(buf + n, r->ring + r->head, k); n += k; r->have -= k; r->head = (r->head + k) % RING;
    }
    ret = n ? (int)n : r->dead ? -1 : 0;
    pthread_mutex_unlock(&r->mx);
    return ret;
}

void cp_usb_rx_stop(struct cp_usb_rx *r)
{
    int i;
    if (!r) return;
    pthread_mutex_lock(&r->mx); r->stop = 1; pthread_mutex_unlock(&r->mx);
    for (i = 0; i < 300 && !r->ended; i++) { struct timespec w = { 0, 10000000 }; if (i % 10 == 0) usbd_abort_pipe(r->in); nanosleep(&w, 0); }
    if (!r->ended) { cp_note("USB: the receiving part does not end"); return; }      /* left as it is: the program ends soon */
    pthread_join(r->th, 0);
    usbd_free_urb(r->urb); usbd_free(r->b);
    free(r);
}

/* ---- sending ----
 * A piece that stands is taken back after TRY ms and sent again, the same bytes. That cannot double it: QNX's driver gives the new transfer
 * the packet number (data toggle) of the one taken back, so if the phone had it already it confirms and drops the second one. (Read from
 * devu-ehci of the QNX 6.3.2 SDK: EHCI_RemoveTDFromEndpoint.) Only for pieces of one packet; a longer one that got half way is an error.
 * How long each size takes is counted, to learn whether the size is what makes them stand.
 * If the chip shows that the phone answers nothing at all to the data (test8 in a tester's car: transmission errors for 46 s, 25 resends), the
 * same again does not help. Then the channel is reset (USB's clear-halt request, both sides count packets from 0 again) and what the phone has
 * not taken is sent afresh. In test9 that got through at once or not at all, up to 64 bytes never got stuck, a quarter of those over 128 did, and
 * the same bytes kept getting stuck: so what is in the packet seems to matter. Therefore the caller is asked (return 1) to send the same thing in
 * another shape: usbmux in shorter pieces, the network with zeros in front. That this frees it is a finding of bmw-cic-mmi; no code copied. Never done while the phone is only busy, and only
 * after the transfer was taken back. Whether a piece had arrived after all is asked of the phone
 * itself: usbmux by its confirmations (cp_mux.c), the network by TCP. */
#define TRY 1500
static const int SIZE[] = { 64, 128, 256, 512, 1 << 30 };
struct cp_usb_tx {
    struct usbd_pipe *out; struct usbd_urb *urb; unsigned char *b; struct wait w; const char *name; size_t most; int ep, said, lost; unsigned resets;
    long long since, told; unsigned tries;           /* the piece being sent: first try when, how many again */
    unsigned won[8];                                 /* stuck pieces that went through at the 1st, 2nd ... try after the first */
    struct { unsigned n, slow, again, max; } c[5];
};
static long long ms_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }

struct cp_usb_tx *cp_usb_tx_start(struct usbd_pipe *out, int ep, const char *name, size_t most)
{
    struct cp_usb_tx *t = calloc(1, sizeof *t);
    if (!t) return 0;
    t->out = out; t->ep = ep & 15; t->name = name; t->most = most; wait_init(&t->w);
    t->urb = usbd_alloc_urb(0); t->b = usbd_alloc(most);
    if (t->urb && t->b) return t;
    cp_usb_tx_stop(t); return 0;
}
void cp_usb_tx_report(struct cp_usb_tx *t)
{
    char b[400]; int i, n = 0;
    for (i = 0; i < 5; i++) if (t->c[i].n)
        n += snprintf(b + n, sizeof b - (size_t)n, "%s%s%d bytes: %u sent, %u over 0.1 s, %u again, longest %u ms", n ? "; " : "", i < 4 ? "up to " : "over ", i < 4 ? SIZE[i] : 512,
                      t->c[i].n, t->c[i].slow, t->c[i].again, t->c[i].max);
    if (n) cp_note("USB %s so far: %s; channel reset %u times; stuck ones went at new try 1: %u, 2: %u, 3: %u, 4: %u, 5: %u, 6: %u, 7: %u, later: %u", t->name, b, t->resets,
                   t->won[0], t->won[1], t->won[2], t->won[3], t->won[4], t->won[5], t->won[6], t->won[7]);
    t->told = ms_now();
}
int cp_usb_tx_write(struct cp_usb_tx *t, const uint8_t *buf, size_t len, int ms)
{
    size_t off = 0, n;
    while (off < len) {
        _uint32 st = 0, got = 0; int rc, i, deaf, took; unsigned left; size_t at = 0;
        if (t->lost) return -1;
        n = len - off; if (n > t->most) n = t->most;
        memcpy(t->b, buf + off, n);
        if (!t->since) { t->since = ms_now(); t->tries = 0; }
        for (;;) {
            deaf = 0; left = 0;
            rc = transfer(t->urb, t->out, URB_DIR_OUT, t->b, n - at, TRY, &t->w, &st, &got, t->ep, !strcmp(t->name, "network") ? LOOK_NET : LOOK, &deaf, &left);
            if (rc == -2 && got == n - at && (st & USBD_URB_STATUS_MASK) == USBD_STATUS_CMP) rc = 0;       /* done just as we took it back */
            if (rc != -2 || ms_now() - t->since >= ms) break;
            if (deaf && left && left <= n - at && (n - at - left) % 512 == 0 && (!got || got == n - at - left)) {
                int e = usbd_reset_pipe(t->out), z; size_t had = n - at - left;
                /* a reset that only one side did would make the phone drop the next packet as a double: until it is confirmed */
                for (z = 0; z < 5 && e; z++) { struct timespec w = { 0, 20000000 }; cp_note("USB %s: channel reset failed (%d), again", t->name, e); nanosleep(&w, 0); e = usbd_reset_pipe(t->out); }
                if (t->resets++ < 5 || e) { if (t->resets < 40) cp_note("USB %s: the phone answers nothing to %u bytes, channel reset (%d)", t->name, left, e); }
                t->tries++;
                if (!at && !had && !off && len == n) return 1;       /* none of it arrived: the caller sends it again in another shape */
                memmove(t->b, t->b + had, left); at += had; continue;
            }
            if (got) break;
            t->tries++;
        }
        if (!rc && got == n - at) got = (_uint32)n;
        took = (int)(ms_now() - t->since); t->since = 0;
        for (i = 0; n > (size_t)SIZE[i]; i++) ;
        t->c[i].n++; t->c[i].again += t->tries; if (took > 100) t->c[i].slow++; if (took > (int)t->c[i].max) t->c[i].max = (unsigned)took;
        if (t->tries && !rc && got == n) t->won[t->tries > 7 ? 7 : t->tries - 1]++;
        if ((took > 1000 || rc || got != n) && t->said++ < 60)
            cp_note("USB %s: sending %u bytes took %d ms, %u times again, code %d, status %08x, %u sent", t->name, (unsigned)n, took, t->tries, rc, (unsigned)st, (unsigned)got);
        if (t->tries && ms_now() - t->told > 15000) cp_usb_tx_report(t);
        if (rc == -3) t->lost = 1;
        if (rc || got != n) return -1;
        off += n;
    }
    return 0;
}
void cp_usb_tx_stop(struct cp_usb_tx *t)
{ if (!t) return; cp_usb_tx_report(t); if (t->lost) return; if (t->urb) usbd_free_urb(t->urb); if (t->b) usbd_free(t->b); free(t); }

/* ---- the network's notices ---- */
struct cp_usb_notes { struct usbd_pipe *p; struct usbd_urb *u; unsigned char *b; size_t packet; struct wait w; int open; };
static int ask(struct cp_usb_notes *n)
{
    int rc; n->w.done = 0;
    usbd_setup_interrupt(n->u, URB_DIR_IN | URB_SHORT_XFER_OK, n->b, (_uint32)n->packet);
    rc = usbd_io(n->u, n->p, on_done, &n->w, USBD_TIME_INFINITY); n->open = !rc;
    if (rc) cp_note("NCM: the phone's notices cannot be read, code %d", rc);
    return rc ? -1 : 0;
}
struct cp_usb_notes *cp_usb_notes_start(struct usbd_pipe *p, size_t packet)
{
    struct cp_usb_notes *n = calloc(1, sizeof *n);
    if (!n) return 0;
    n->p = p; n->packet = packet < 16 ? 16 : packet > 64 ? 64 : packet; wait_init(&n->w);
    n->u = usbd_alloc_urb(0); n->b = usbd_alloc(64);
    if (n->u && n->b && !ask(n)) return n;
    cp_usb_notes_stop(n); return 0;
}
int cp_usb_notes_next(struct cp_usb_notes *n, uint8_t *buf, size_t max, int ms)
{
    _uint32 st, got;
    if (!n->open && ask(n)) return -1;
    if (!wait_for(&n->w, ms)) return 0;
    n->open = 0; usbd_urb_status(n->u, &st, &got);
    if ((st & USBD_URB_STATUS_MASK) != USBD_STATUS_CMP) { cp_note("NCM: reading a notice failed, status %08x", (unsigned)st); return -1; }
    if (got > max) got = (_uint32)max; memcpy(buf, n->b, got); return (int)got;
}
void cp_usb_notes_stop(struct cp_usb_notes *n)
{
    if (!n) return;
    if (n->open) { usbd_abort_pipe(n->p); if (!wait_for(&n->w, 2000)) { cp_note("NCM: the notice cannot be taken back"); return; } }
    if (n->u) usbd_free_urb(n->u); if (n->b) usbd_free(n->b); free(n);
}
