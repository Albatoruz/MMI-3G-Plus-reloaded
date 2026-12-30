/* The live AVI (avilive.c) as a file in the MMI's file system. The player opens and reads it like any video on
 * the card; reads that are ahead of the live picture wait (deferred reply), they never block the other clients.
 * Only the one path is taken over, only while we run, only in memory: nothing on the card changes. */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include "avilive.h"
#include "livefile.h"

#define MAXPEND 16
#define MAXREAD 65536
typedef struct { int rcvid; long off, n; iofunc_ocb_t *ocb; int move; } pend_t;
static avilive_t *av;
int livefile_20min;                 /* the film as before: ends after 20 minutes */
static void (*lg)(const char *, ...);
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static pend_t pend[MAXPEND];
static int npend, nopen, run, id = -1;
static dispatch_t *dpp;
static iofunc_attr_t attr;
static resmgr_connect_funcs_t cf;
static resmgr_io_funcs_t iof;
static pthread_t th_disp, th_tick;
static char fpath[256];
static long nread, lastoff;
static long long mk_t0, mk_in, mk_rd;          /* the key path log: push, into the film, read by the player (us, 0 = not yet) */
static int mk_on;

static long long now_us(void)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

/* mutex held. 1 = replied */
static int serve(pend_t *p, unsigned char *b)
{
    long r = avilive_read(av, p->off, b, p->n > MAXREAD ? MAXREAD : p->n);
    if (r == AVILIVE_WAIT) return 0;
    if (r == AVILIVE_GONE) { lg("live file: read at %ld is too old", p->off); MsgError(p->rcvid, EIO); return 1; }
    if (p->move) p->ocb->offset = p->off + r;
    if (r == 0) lg("live file: read at %ld -> end of file", p->off);
    nread += r / 1024; lastoff = p->off;
    if (mk_on && !mk_rd && avilive_mark_state(av) == 3) mk_rd = now_us();
    MsgReply(p->rcvid, r, b, r);
    return 1;
}

static int io_read_live(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *o)
{
    static unsigned char b[MAXREAD]; iofunc_ocb_t *ocb = (iofunc_ocb_t *)o; pend_t p; int st, xt;
    if ((st = iofunc_read_verify(ctp, msg, ocb, NULL)) != EOK) return st;
    p.n = msg->i.nbytes; p.rcvid = ctp->rcvid; p.ocb = ocb; p.move = 1; p.off = (long)ocb->offset;
    xt = msg->i.xtype & _IO_XTYPE_MASK;
    if (xt == _IO_XTYPE_OFFSET) { p.off = (long)((struct _xtype_offset *)(&msg->i + 1))->offset; p.move = 0; }
    else if (xt != _IO_XTYPE_NONE) return ENOSYS;
    if (p.n <= 0) { _IO_SET_READ_NBYTES(ctp, 0); return _RESMGR_NPARTS(0); }
    pthread_mutex_lock(&mx);
    if (!serve(&p, b)) {
        if (npend == MAXPEND) { pthread_mutex_unlock(&mx); return EAGAIN; }
        pend[npend++] = p;
    }
    pthread_mutex_unlock(&mx);
    return _RESMGR_NOREPLY;
}
static int io_unblock_live(resmgr_context_t *ctp, io_pulse_t *msg, RESMGR_OCB_T *ocb)
{
    int i; (void)msg; (void)ocb;
    pthread_mutex_lock(&mx);
    for (i = 0; i < npend; i++) if (pend[i].rcvid == ctp->rcvid) {
        MsgError(ctp->rcvid, EINTR); pend[i] = pend[--npend];
        pthread_mutex_unlock(&mx);
        return _RESMGR_NOREPLY;
    }
    pthread_mutex_unlock(&mx);
    return iofunc_unblock_default(ctp, msg, ocb);
}
static int io_open_live(resmgr_context_t *ctp, io_open_t *msg, RESMGR_HANDLE_T *h, void *extra)
{
    int r = iofunc_open_default(ctp, msg, h, extra);
    if (r == EOK) {
        pthread_mutex_lock(&mx);
        if (nopen++ == 0) { avilive_restart(av, now_us()); nread = 0; }
        lg("live file: opened by pid %d (%d open)", (int)ctp->info.pid, nopen);
        pthread_mutex_unlock(&mx);
    }
    return r;
}
static int io_close_live(resmgr_context_t *ctp, void *reserved, RESMGR_OCB_T *ocb)
{
    char s[300]; int i;
    pthread_mutex_lock(&mx);
    for (i = 0; i < npend; ) if (pend[i].ocb == (iofunc_ocb_t *)ocb) { MsgError(pend[i].rcvid, EBADF); pend[i] = pend[--npend]; } else i++;
    if (nopen > 0) nopen--;
    avilive_stats(av, s, sizeof s);
    if (!nopen) avilive_idle(av, 0);
    lg("live file: closed (%d open), read %ld KB, last at %ld; %s", nopen, nread, lastoff, s);
    pthread_mutex_unlock(&mx);
    return iofunc_close_ocb_default(ctp, reserved, ocb);
}

static void *disp_thread(void *x)
{
    dispatch_context_t *c = dispatch_context_alloc(dpp); (void)x;
    while (run && c) { dispatch_context_t *d = dispatch_block(c); if (!d) { if (!run) break; continue; } c = d; dispatch_handler(c); }
    return 0;
}
static void *tick_thread(void *x)
{
    static unsigned char b[MAXREAD]; int i, n = 0; (void)x;
    while (run) {
        usleep(5000);
        pthread_mutex_lock(&mx);
        if (nopen) avilive_tick(av, now_us());
        if (mk_on && !mk_in && avilive_mark_state(av) >= 2) mk_in = now_us();
        for (i = 0; i < npend; ) if (serve(&pend[i], b)) pend[i] = pend[--npend]; else i++;
        if (nopen && ++n >= 2000) { char s[300]; n = 0; avilive_stats(av, s, sizeof s); lg("live file: read %ld KB, last at %ld; %s", nread, lastoff, s); }
        pthread_mutex_unlock(&mx);
    }
    return 0;
}

int livefile_start(const char *path, int w, int h, int fps, int lead, void (*log)(const char *, ...))
{
    resmgr_attr_t ra; pthread_attr_t pa;
    lg = log; snprintf(fpath, sizeof fpath, "%s", path);
    av = avilive_new(w, h, fps, lead, log);
    if (!av) { log("live file: no memory"); return -1; }
    { const char *e = strrchr(path, '.'); if (e && !strcmp(e, ".mp4")) avilive_format(av, livefile_20min ? AVILIVE_MP4 : AVILIVE_MP4R, 0); }
    dpp = dispatch_create();
    if (!dpp) return -1;
    memset(&ra, 0, sizeof ra); ra.nparts_max = 1; ra.msg_max_size = 4096;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cf, _RESMGR_IO_NFUNCS, &iof);
    cf.open = io_open_live; iof.read = io_read_live; iof.unblock = io_unblock_live; iof.close_ocb = io_close_live;
    iofunc_attr_init(&attr, S_IFREG | 0444, NULL, NULL);
    run = 1;
    pthread_attr_init(&pa); pthread_attr_setstacksize(&pa, 32768);
    /* the path itself is attached by livefile_push once the phone's stream has started */
    if (pthread_create(&th_tick, &pa, tick_thread, 0)) return -1;
    return 0;
}
static int attach(void)
{
    resmgr_attr_t ra; pthread_attr_t pa;
    memset(&ra, 0, sizeof ra); ra.nparts_max = 1; ra.msg_max_size = 4096;
    attr.nbytes = avilive_size(av);
    id = resmgr_attach(dpp, &ra, fpath, _FTYPE_ANY, _RESMGR_FLAG_BEFORE, &cf, &iof, &attr);
    if (id == -1) { lg("live file: cannot take over %s: %s", fpath, strerror(errno)); return -1; }
    pthread_attr_init(&pa); pthread_attr_setstacksize(&pa, 32768);
    if (pthread_create(&th_disp, &pa, disp_thread, 0)) return -1;
    lg("live file: %s is now the live picture", fpath);
    return 0;
}
void livefile_mark(void)
{
    if (!av) return;
    pthread_mutex_lock(&mx); avilive_mark_next(av); mk_t0 = now_us(); mk_in = mk_rd = 0; mk_on = 1; pthread_mutex_unlock(&mx);
}
int livefile_mark_times(double *in_ms, double *rd_ms)
{
    int r = 0; long long t = now_us();
    if (!av) return 0;
    pthread_mutex_lock(&mx);
    if (mk_on && mk_rd) { *in_ms = mk_in ? (mk_in - mk_t0) / 1000.0 : -1; *rd_ms = (mk_rd - mk_t0) / 1000.0; mk_on = 0; r = 1; }
    else if (mk_on && t - mk_t0 > 3000000) { *in_ms = mk_in ? (mk_in - mk_t0) / 1000.0 : -1; *rd_ms = -1; mk_on = 0; r = 2; }
    pthread_mutex_unlock(&mx);
    return r;
}
void livefile_push(const unsigned char *d, int n)
{
    static int tried; int ready, w, i;
    if (!av) return;
    /* the phone waits for our answer: no pile of pictures, so the delay cannot grow */
    for (i = 0; i < 50; i++) {
        pthread_mutex_lock(&mx); w = nopen ? avilive_waiting(av) : 0; pthread_mutex_unlock(&mx);
        if (w < 2) break;
        usleep(4000);
    }
    pthread_mutex_lock(&mx); avilive_push(av, d, n); ready = avilive_ready(av); pthread_mutex_unlock(&mx);
    if (ready && !tried) { tried = 1; attach(); }
}
long livefile_too_big(void) { long r = 0; if (av) { pthread_mutex_lock(&mx); r = avilive_too_big(av); pthread_mutex_unlock(&mx); } return r; }
void livefile_resync(void) { if (av) { pthread_mutex_lock(&mx); avilive_idle(av, 0); pthread_mutex_unlock(&mx); } }
void livefile_session(void) { if (av) { pthread_mutex_lock(&mx); avilive_idle(av, 1); pthread_mutex_unlock(&mx); } }
int livefile_ready(void)
{
    int r = 0;
    if (av && id != -1) { pthread_mutex_lock(&mx); r = avilive_ready(av); pthread_mutex_unlock(&mx); }
    return r;
}
int livefile_want_key(void)
{
    int r; if (!av) return 0;
    pthread_mutex_lock(&mx); r = avilive_want_key(av); pthread_mutex_unlock(&mx);
    return r;
}
void livefile_stop(void)
{
    int i;
    if (id != -1) resmgr_detach(dpp, id, _RESMGR_DETACH_ALL);
    run = 0;
    pthread_mutex_lock(&mx);
    for (i = 0; i < npend; i++) MsgError(pend[i].rcvid, EIO);
    npend = 0;
    pthread_mutex_unlock(&mx);
}
