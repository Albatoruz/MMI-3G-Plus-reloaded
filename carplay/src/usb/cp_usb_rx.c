/* See cp_usb_rx.h. Our own code. */
#include "cp_usb_rx.h"
#include "../cp_note.h"
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/usbdi.h>

#define XFER 16384
#define RING (256 * 1024)
struct cp_usb_rx {
    struct usbd_pipe *in; struct usbd_urb *urb; unsigned char *b;
    pthread_t th; pthread_mutex_t mx; pthread_cond_t cv;
    int stop, dead; size_t head, have; uint8_t ring[RING];
};

static void *reader(void *x)
{
    struct cp_usb_rx *r = x; int bad = 0;
    for (;;) {
        _uint32 st = 0, got = 0; int rc; size_t i, at;
        usbd_setup_bulk(r->urb, URB_DIR_IN | URB_SHORT_XFER_OK, r->b, XFER);
        rc = usbd_io(r->urb, r->in, 0, 0, 1000);
        usbd_urb_status(r->urb, &st, &got);
        pthread_mutex_lock(&r->mx);
        if (r->stop) break;
        if (rc != 0 && rc != ETIMEDOUT) { cp_note("USB: receiving failed, code %d, status %x (%d)", rc, (unsigned)st, bad + 1); if (++bad >= 5) { cp_note("USB: receiving given up: unplugged?"); r->dead = 1; pthread_cond_signal(&r->cv); break; } got = 0; }
        else bad = 0;
        if (got > XFER) got = XFER;
        while (got && r->have + got > RING && !r->stop) {      /* nobody reads: hold the phone back, lose nothing */
            struct timespec w = { 0, 5000000 };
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

struct cp_usb_rx *cp_usb_rx_start(struct usbd_pipe *in)
{
    struct cp_usb_rx *r = calloc(1, sizeof *r);
    if (!r) return 0;
    r->in = in; r->urb = usbd_alloc_urb(0); r->b = usbd_alloc(XFER);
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
    if (!r) return;
    pthread_mutex_lock(&r->mx); r->stop = 1; pthread_mutex_unlock(&r->mx);
    usbd_abort_pipe(r->in);
    pthread_join(r->th, 0);
    usbd_free_urb(r->urb); usbd_free(r->b);
    free(r);
}
