/* See fbscreen.h. fbs_push() returns when the picture is drawn: the caller acknowledges it to the phone only then,
 * so the phone sends no more than we can draw and no delay builds up. */
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "fbscreen.h"
#include "lmfb.h"
#include "lmshow.h"
#include "yuvdraw.h"
#include "swdec/h264bsd_decoder.h"
#include "swdec/fast.h"
#define W 800
#define H 480
#define MBS ((W / 16) * (H / 16))
#define LAYER 90
uint64_t aa_mono_us(void);

static void (*say)(const char *, ...);
static lmfb_t fb;
static storage_t *dec; static int dec_on;
static volatile int shown; static int allowed = 1;
static int first, ready, bad_size, need_key, failed;
static uint64_t key_at;
static u32 have[2][MBS]; static unsigned shadow[2][W * H * 3 / 8]; static int blank[2];
static clock_t cpu0;
static struct { int n; uint64_t t0, dec, draw, flip, worst; } st;

/* showing a buffer waits for the screen: second thread */
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int job, flip_err;
static void *flipper(void *a)
{
    for (;;) {
        int e;
        pthread_mutex_lock(&mx); while (!job) pthread_cond_wait(&cv, &mx); pthread_mutex_unlock(&mx);
        e = lmfb_flip(&fb);
        pthread_mutex_lock(&mx); job = 0; flip_err |= e; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mx);
    }
    return a;
}
static int flip_wait(void)
{
    int e;
    pthread_mutex_lock(&mx); while (job) pthread_cond_wait(&cv, &mx); e = flip_err; pthread_mutex_unlock(&mx);
    return e;
}
static void flip_start(void) { pthread_mutex_lock(&mx); job = 1; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mx); }

/* Most of Audi's threads run at priority 10, many of them busy (Google Earth, the menu's animations). We take 11 for at most
 * 70 of every 100 ms and share equally at 10 for the rest, so the menu, and with it the reversing camera, always gets time. */
static int boost_ms = 50, burst_ms = 70, share = -1;      /* steady: enough for 30 pictures/s of a calm map; burst: menus */
void fbs_boost(int ms) { boost_ms = ms > 80 ? 80 : ms; if (burst_ms < ms || ms <= 0) burst_ms = boost_ms; }
static void boost(int ms)
{
#ifdef __QNXNTO__
    struct sched_param p; int e;
    if (ms == share || (ms <= 0 && share < 0)) return;
    memset(&p, 0, sizeof p);
    if (ms <= 0) { p.sched_priority = 10; if (!pthread_setschedparam(pthread_self(), SCHED_RR, &p)) share = 0; return; }
    p.sched_priority = 11; p.sched_ss_low_priority = 10; p.sched_ss_max_repl = 10;
    p.sched_ss_repl_period.tv_nsec = 100000000; p.sched_ss_init_budget.tv_nsec = ms * 1000000;
    e = pthread_setschedparam(pthread_self(), SCHED_SPORADIC, &p);
    if (e || share < 0) say("screen: priority 11 for %d of 100 ms: %s", ms, e ? strerror(e) : "ok");
    share = ms;
#endif
}
static int decoding = 1;
void fbs_decoder(int on) { decoding = on; }
static uint64_t burst_to, yield_to; static volatile uint64_t beat, grace_to; static volatile int rescued;
void fbs_grace(int s) { grace_to = aa_mono_us() + (uint64_t)s * 1000000; }
void fbs_burst(void) { burst_to = aa_mono_us() + 1500000; }
void fbs_yield(void) { yield_to = aa_mono_us() + 1500000; }
void fbs_tick(void)
{
    uint64_t t = beat = aa_mono_us();
    boost(!decoding || t < yield_to ? 0 : t < burst_to ? burst_ms : boost_ms);
}

/* Our main loop hangs (USB, picture chip) while our layer is in front: the user must get Audi's menu back. */
static volatile int covered;
static void *watchdog(void *a)
{
#ifdef __QNXNTO__
    struct sched_param p; memset(&p, 0, sizeof p); p.sched_priority = 13; pthread_setschedparam(pthread_self(), SCHED_RR, &p);
#endif
    for (;;) {
        int m = LM_HMI;
        usleep(500000);
        if (shown && !covered && beat && aa_mono_us() - beat > 4000000 && aa_mono_us() > beat && aa_mono_us() > grace_to) { shown = 0; rescued = 1; lm_show(&m, 1); }
    }
    return a;
}
int fbs_rescued(void) { int r = rescued; rescued = 0; return r; }

static void on_sig(int s) { int m = LM_HMI; signal(s, SIG_DFL); if (shown) lm_show(&m, 1); _exit(9); }

int fbs_open(void (*log)(const char *, ...))
{
    pthread_t th;
    say = log;
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGSEGV, on_sig);
#ifdef SIGBUS
    signal(SIGBUS, on_sig);
#endif
#ifdef SIGPIPE
    signal(SIGPIPE, SIG_IGN);
#endif
    int opened = lmfb_open(&fb, LAYER, W, H, LMFB_ARGB8888 | LMFB_CPU_FAST);
#ifdef AMI_AVC
    if (getenv("MMI_AMI_VIEW")) {
        if (!fb.display_w || !fb.display_h) {
            say("Display mode unavailable, assuming %dx%d", W, H);
        } else if (fb.display_w != W || fb.display_h != H) {
            say("Display mode %dx%d unsupported, leaving CarPlay", fb.display_w, fb.display_h);
            lmfb_close(&fb);
            return -1;
        } else say("Display mode %dx%d from QNX", fb.display_w, fb.display_h);
    }
#endif
    if (opened) {
        say("screen: %s failed (%d)", fb.step, fb.err); lmfb_close(&fb); return -1;
    }
    if (!(dec = h264bsdAlloc())) { say("screen: no memory"); lmfb_close(&fb); return -1; }
    if (pthread_create(&th, NULL, flipper, NULL)) { say("screen: no thread"); lmfb_close(&fb); return -1; }
#ifdef __QNXNTO__
    if (boost_ms > 0) {      /* the layer manager takes over the caller's priority: swapping must not wait for our decoder */
        struct sched_param p; memset(&p, 0, sizeof p); p.sched_priority = 12;
        if (pthread_setschedparam(th, SCHED_RR, &p)) say("screen: swap priority failed");
    }
#endif
    if (decoding) boost(boost_ms);
    beat = aa_mono_us();
    if (pthread_create(&th, NULL, watchdog, NULL)) say("screen: no watchdog");
    say("screen: layer %d ready", LAYER);
    return 0;
}

void fbs_session(void)
{
    if (dec_on) { h264bsdShutdown(dec); fast_reset(); }
    dec_on = !h264bsdInit(dec, 1);
    if (!dec_on) say("screen: decoder start failed");
    blank[0] = blank[1] = 0;
    first = 1; ready = 0; bad_size = 0; need_key = 0; key_at = 0;
    memset(&st, 0, sizeof st);
}

void fbs_allow(int on) { if (on && !allowed) first = 1; allowed = on; }      /* first: come up with the next picture */
/* Reversing camera on the screen: nothing of ours may change what is shown, in either direction. */
void fbs_cover(int on) { covered = on; }
static int over;
int fbs_show(void)
{
    int l[2] = { LM_HMI, LAYER };
    if (covered) return 0;
    if (lm_show(over ? l : l + 1, over ? 2 : 1) < 0) { say("screen: show failed"); return -1; }
    shown = 1;
    return 0;
}
/* pages.bin: "AAPG", count, offsets; page = 256 colours, then runs { length, colour } (little endian, like this CPU) */
static unsigned char *pages; static unsigned pages_n;
void fbs_pages(const char *file)
{
    FILE *f = fopen(file, "rb"); long n = 0;
    if (f) { fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); }
    if (n > 8 && n < 4000000 && (pages = malloc(n)) && (fread(pages, 1, n, f) != (size_t)n || memcmp(pages, "AAPG", 4))) { free(pages); pages = 0; }
    pages_n = pages ? n : 0;
    if (f) fclose(f);
    if (!pages) say("screen: no pages from %s", file);
}
int fbs_page(int n)
{
    static u32 row[W]; u32 pal[256], cnt, off; const unsigned char *p, *end; int x = 0, y = 0, k;
    if (!pages || failed) return -1;
    memcpy(&cnt, pages + 4, 4);
    if (n < 0 || (u32)n >= cnt || 8 + 4 * cnt > pages_n) return -1;
    memcpy(&off, pages + 8 + 4 * n, 4);
    if (off + sizeof pal > pages_n) return -1;
    memcpy(pal, pages + off, sizeof pal); p = pages + off + sizeof pal; end = pages + pages_n;
    if (flip_wait()) return -1;
    k = fb.cur;
    while (y < H && p + 1 < end) {
        int c = p[0]; u32 v = pal[p[1]]; p += 2;
        while (c-- > 0 && y < H) {
            row[x++] = v;
            if (x == W) { px_row((u32 *)(fb.b[k].px + y * fb.b[k].stride), row, W); x = 0; y++; }
        }
    }
    ready = 0; blank[0] = blank[1] = 0;         /* the next Android Auto picture is drawn completely */
    flip_start(); if (flip_wait()) return -1;
    return fbs_show();
}
void fbs_hide(void)
{
    int m = LM_HMI;
    flip_wait();
    if (!covered && shown) { shown = 0; lm_show(&m, 1); say("screen: Audi's menu again"); }
}
/* Audi's layer, holding only one of its small windows, in front of ours */
void fbs_window(int on) { if (over == on) return; over = on; if (shown) fbs_show(); }
void fbs_close(void) { fbs_hide(); lmfb_close(&fb); }

void fbs_left(void) { shown = 0; }
int fbs_ready(void) { return ready && !failed && !bad_size; }

int fbs_want_key(void)
{
    uint64_t t = aa_mono_us();
    if (!need_key || (key_at && t - key_at < 2000000)) return 0;
    need_key = 0; key_at = t;
    return 1;
}

#ifdef AMI_AVC
static unsigned draws;
unsigned fbs_draws(void) { return draws; }
#endif

static void picture(const u8 *pic)
{
    const u32 *now = fast_map(pic, MBS);
    uint64_t t = aa_mono_us(), u; int k;
    if (flip_wait()) { if (!failed) { failed = 1; say("screen: %s failed (%d)", fb.step, fb.err); } return; }
    u = aa_mono_us(); st.flip += u - t;
    k = fb.cur;
    if (!now) return;
    if (!blank[k]) { blank[k] = 1; yuv_blank(have[k], (u8 *)shadow[k], MBS, fb.b[k].px, fb.b[k].stride); }
    yuv_draw(pic, W / 16, H / 16, now, have[k], (u8 *)shadow[k], fb.b[k].px, fb.b[k].stride);
    t = aa_mono_us(); st.draw += t - u;
    flip_start(); ready = 1;
    if (first && allowed) { first = 0; flip_wait(); if (!fbs_show()) say("screen: first picture shown"); }
#ifdef AMI_AVC
    draws++;
#endif
    st.n++;
}

#ifdef AMI_AVC
void fbs_planar(const unsigned char *pic, const unsigned char *rows, int full_range)
{
    u32 *map = fast_map(pic, MBS);
    int row, col;
    if (!map || failed) return;
    if (!ready) yuv_init(full_range);
    bad_size = 0;
    for (row=0; row<H/16; row++) if (rows[row]) {
        u32 stamp = fast_new();
        for (col=0;col<W/16;col++) map[row*(W/16)+col] = stamp;
    }
    picture(pic);
}
#endif

void fbs_push(unsigned char *d, int n)
{
    uint64_t t0 = aa_mono_us(), t; int spin = 0;
    if (!dec_on || failed) return;
    if (!st.t0) { st.t0 = t0; cpu0 = clock(); }
    while (n > 0 && spin < 4) {
        u32 used = 0, id, idr, err; u8 *pic; int r = h264bsdDecode(dec, d, n, 0, &used);
        d += used; n -= used; spin = used ? 0 : spin + 1;       /* 0 bytes used = call again with the same data */
        if (r == H264BSD_HDRS_RDY) {
            u32 w = h264bsdPicWidth(dec) * 16, h = h264bsdPicHeight(dec) * 16;
            bad_size = w != W || h != H;
            say("screen: picture %lux%lu%s", (unsigned long)w, (unsigned long)h, bad_size ? ", not usable" : "");
            yuv_init(h264bsdVideoRange(dec));
        } else if (r == H264BSD_PIC_RDY) {
            while ((pic = h264bsdNextOutputPicture(dec, &id, &idr, &err))) {
                if (err) need_key = 1;
                if (!bad_size) picture(pic);
            }
        } else if (r >= H264BSD_ERROR) {
#ifdef AMI_AVC
            static unsigned errors;
            if (++errors <= 4) say("AVC h264bsd error=%d",r);
#endif
            need_key = 1;
            if (!used) break;
        }
    }
    t = aa_mono_us(); st.dec += t - t0;
    if (t - t0 > st.worst) st.worst = t - t0;
    if (st.n >= 150) {
        unsigned long k = st.n, all = (unsigned long)(st.dec / k), dr = (unsigned long)(st.draw / k), fl = (unsigned long)(st.flip / k);
        say("screen: %.1f pictures/s; per picture decode %.1f, draw %.1f, wait %.1f ms, longest %.0f ms; own CPU %.1f ms",
            k * 1e6 / (double)(t - st.t0), (all - dr - fl) / 1000.0, dr / 1000.0, fl / 1000.0, st.worst / 1000.0,
            (clock() - cpu0) * 1000.0 / CLOCKS_PER_SEC / k);
        memset(&st, 0, sizeof st); st.t0 = t; cpu0 = clock();
    }
}
