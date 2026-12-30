/*
 * Whole-chain CarPlay bring-up skeleton for the MMI (QNX only). It runs the real sequence end to
 * end on the car: wait for the iPhone, switch it to CarPlay, open the usbmux bulk pipes, bring up
 * the multiplexer, then lockdown — "Trust this computer", StartSession (real TLS), start the CarKit
 * service, open its (second-TLS) channel, run iAP2 identification + MFi authentication over it, and
 * bring up IPv6 (lwIP) over the NCM link, then AirPlay: pairing, session, and the picture on the video chip. Sound is taken but not played.
 * CP_VIDEO = folder with cp-chip, blank25.mp4, cpdsp.bin (empty: pictures are only counted), CP_SECONDS, CP_FPS, MFI_DIR.
 *
 * This links the real cp_tls (not the stub) and the libusbdi bulk adapter, so it only builds for
 * the MMI and is meant to be run in the car. It is the first program that would make a real iPhone
 * show its Trust prompt. The one remaining unknown is whether Apple accepts the software identity.
 */
#include "cp_usb.h"
#include "cp_usb_mux.h"
#include "cp_usb_ncm.h"
#include "cp_mux.h"
#include "cp_ncm.h"
#include "cp_lockdown.h"
#include "cp_carkit.h"
#include "cp_iap2.h"
#include "cp_iap2_auth.h"
#include "cp_carplay_session.h"
#include "cp_mfi.h"
#include "cp_netif.h"
#include "cp_entropy.h"
#include "cp_plist.h"
#include "cp_apserver.h"
#include "cp_airplay.h"
#include "cp_appair.h"
#include "cp_apmedia.h"
#include "cp_video_car.h"
#include "chipctl.h"
#include "cpdsp.h"
#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/ip6_addr.h"
#include "lwip/timeouts.h"
#include "lwip/sys.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdarg.h>
#include <time.h>
#include <devctl.h>
#include <sys/procfs.h>

/* every line of the log begins with the seconds since the MMI started: the same clock in all parts, not moved when the MMI sets its time */
static int stamped(const char *f, ...)
{
    static int inside; char b[600]; va_list v; struct timespec t; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v);
    clock_gettime(CLOCK_MONOTONIC, &t); if (inside) fputs(b, stdout); else fprintf(stdout, "[%7.2f] %s", t.tv_sec + t.tv_nsec / 1e9, b);
    inside = b[0] && b[strlen(b) - 1] != '\n'; return 0;
}
#define printf stamped

/* how busy the MMI's processor was since the last call (procnto's idle thread), and this program's part. As Android Auto measures it. */
static void load(void)
{
    static uint32_t last; static unsigned long long idle0, own0; static int f1 = -1, f2 = -1; procfs_status st; procfs_info pi; char p[40]; uint32_t t = sys_now(); double d;
    if (f1 < 0) f1 = open("/proc/1/as", O_RDONLY);
    if (f2 < 0) { snprintf(p, sizeof p, "/proc/%d/as", (int)getpid()); f2 = open(p, O_RDONLY); }
    memset(&st, 0, sizeof st); st.tid = 1; memset(&pi, 0, sizeof pi);
    if (f1 < 0 || f2 < 0 || devctl(f1, DCMD_PROC_TIDSTATUS, &st, sizeof st, 0) || devctl(f2, DCMD_PROC_INFO, &pi, sizeof pi, 0)) return;
    d = (t - last) * 1e6;
    if (last && d > 0) printf("load: the MMI's processor busy %.0f%%, this program %.0f%% (last %u s)\n", 100 - 100 * (double)(st.sutime - idle0) / d, 100 * (double)(pi.utime + pi.stime - own0) / d, (unsigned)(t - last) / 1000);
    idle0 = st.sutime; own0 = pi.utime + pi.stime; last = t;
}

/* Where the user places their MFi identity on the car for a development test. The files are NEVER
 * committed, never built into this binary, and never shipped on a card image: the user copies
 * certificate.p7b + identity.pk8 here themselves, understanding the identity may be revoked. */
#ifndef MFI_DIR
#define MFI_DIR "/fs/sda0/carplay/mfi"
#endif

static void logline(void *x, const char *l) { (void)x; printf("[usb] %s\n", l); }

/* iAP2 link transport over the CarKit channel. */
static int ck_iap2_write(void *c, const uint8_t *b, size_t n) { return cp_carkit_send((struct cp_carkit *)c, b, n); }
static int ck_iap2_read(void *c, uint8_t *b, size_t n, int t) { return cp_carkit_recv((struct cp_carkit *)c, b, n, t); }

/* Capture the iAP2 control messages the iPhone sends during the CarPlay bootstrap (id + length only),
 * so the car log reveals the real CarPlayAvailability id even if our best-known value is off. */
static void iap2_trace(void *t, uint16_t id, size_t len)
{ (void)t; printf("iAP2 <= id 0x%04X (%u bytes)\n", id, (unsigned)len); }

/* Runs iAP2 identification + MFi authentication, then the CarPlay bootstrap (CarPlayStartSession),
 * over an open CarKit channel. On success returns the still-open link (so AirPlay can resend
 * StartSession) and sets *mfi_out; the caller closes both. NULL on any failure. */
static struct cp_iap2 *run_iap2(struct cp_carkit *ck, int usb_iface, struct cp_mfi **mfi_out)
{
    struct cp_iap2_io iio;
    struct cp_iap2 *link;
    struct cp_mfi *mfi;
    *mfi_out = 0;
    iio.write = ck_iap2_write; iio.read = ck_iap2_read; iio.ctx = ck;
    link = cp_iap2_open(&iio, 10000);
    if (!link) { printf("iAP2 link sync failed\n"); return 0; }
    printf("iAP2 link up.\n");
    { const char *dir = getenv("MFI_DIR"); if (!dir || !*dir) dir = MFI_DIR;
    mfi = cp_mfi_local_load(dir, cp_rng, 0);
    if (!mfi) printf("no MFi identity in %s\n", dir); }
    if (!mfi) { cp_iap2_close(link); return 0; }
    if (cp_iap2_authenticate(link, mfi, usb_iface, 30000) != 0) {
        printf("iAP2 authentication failed (identity rejected, or a protocol/transport issue).\n");
        cp_mfi_local_free(mfi); cp_iap2_close(link); return 0;
    }
    printf("DONE: iAP2 AUTHENTICATION SUCCEEDED — Apple accepts the software identity on this car.\n");
    *mfi_out = mfi;
    return link;
}

/* Brings up the NCM network interface and reads one Ethernet frame, to show the IP-over-USB link
 * is alive (the iPhone sends IPv6 neighbour/router traffic once the link is up). The IP stack
 * (lwIP) and AirPlay are not built yet, so this only proves the pipe carries frames. */
static void run_airplay(struct cp_netif *netif, struct cp_iap2 *link, struct cp_mfi *mfi);

static void run_network(struct cp_usb *u, const struct cp_usb_result *res, struct cp_iap2 *link, struct cp_mfi *mfi)
{
    struct cp_ncm_io nio;
    struct cp_usb_ncm *un;
    struct cp_ncm *ncm;
    struct cp_netif netif;
    int i;
    un = cp_usb_open_ncm(u, res, &nio);
    if (!un) { printf("NCM interface not opened (no CDC-Data interface found)\n"); return; }
    ncm = cp_ncm_open(&nio);
    if (!ncm) { printf("cp_ncm_open failed\n"); cp_usb_close_ncm(un); return; }
    lwip_init();
    if (cp_netif_start(&netif, ncm) != 0) { printf("lwIP netif start failed\n"); cp_ncm_close(ncm); cp_usb_close_ncm(un); return; }
    printf("NCM + lwIP up; bringing up IPv6 over the link...\n");
    for (i = 0; i < 400 && !cp_netif_has_ip6(&netif); i++) cp_netif_poll(&netif, 10);
    if (cp_netif_has_ip6(&netif)) {
        printf("DONE: IPv6 link-local is up over the wired CarPlay link.\n");
        run_airplay(&netif, link, mfi);
    } else {
        printf("IPv6 did not come up within the timeout (frames sent: %u).\n", netif.tx_frames);
    }
    cp_ncm_close(ncm);
    cp_usb_close_ncm(un);
}

/* ---- the session: one loop feeds lwIP, the AirPlay channels and the video chip; a second thread keeps the iAP2 link served ---- */
static struct {
    struct cp_netif *netif; struct cp_iap2 *link; struct cp_carplay_target to; struct cp_apserver srv; struct airplay ap; struct ap_pair pair; struct ap_media media;
    volatile int connected, quit; int video, showing, gone; uint32_t asked, said, shown; unsigned long was, dead; uint32_t end, beat;
} S;
static void apline(const char *l) { printf("AirPlay: %s\n", l); }
static void picture(void *c, const uint8_t *b, int n, int conf)
{ (void)c; (void)conf; if (!S.video) return; if (!S.showing) { S.showing = 1; cp_vcar_show(1); } if (cp_vcar_push(b, n)) S.video = 0; }
/* what our decoder on the chip counted */
static void chip_line(void)
{
    struct cpd_stat c;
    if (cpd_car_status(&c)) { printf("decoder: no answer from the video chip\n"); return; }
    printf("decoder: opened %u, calls %u, pictures %u, repeats %u, errors %u (last %x), cut %u, clocks last %u most %u, memory %u, largest free %u, stage %u, cached %u\n",
           c.opened, c.calls, c.pictures, c.repeats, c.errors, c.last_error, c.cut, c.clocks_last, c.clocks_most, c.memory, c.pool_free, c.stage, c.cached);
}
static void session_pump(void *ctx)
{
    int i, r = 0; uint32_t now; (void)ctx;
    for (i = 0; i < 24 && (r = cp_netif_poll(S.netif, i ? 0 : 3)) > 0; i++) S.dead = 0;
    if (r < 0 && ++S.dead > 300) { if (!S.gone) printf("the iPhone is gone from USB\n"); S.gone = 1; }
    netif_poll(&S.netif->nif); ap_media_tick(&S.media); now = sys_now();
    if (S.video) {
        int ev = cp_vcar_tick();
        if (ev & CHIP_SHOWN && !S.shown) { S.shown = now; printf("DONE: CARPLAY PICTURE ON THE SCREEN\n"); }
        if (ev & CHIP_DEAD) { printf("the video chip gave up: no picture\n"); S.video = 0; }
        if (S.media.sc && cp_vcar_want_key() && now - S.asked > 1000) { S.asked = now; printf("asking for a key picture: %s\n", ap_media_key(&S.media) ? "could not" : "sent"); }
        if (S.showing && !S.media.sc) { S.showing = 0; cp_vcar_show(0); }
    }
    if (S.media.sc && now - S.said > 5000) {
        struct cpd_stat st; unsigned long d = S.media.pictures - S.was;
        printf("from the phone: %lu pictures (%lu.%lu a second), %lu bad", S.media.pictures, S.said ? d * 1000 / (now - S.said) : 0, S.said ? d * 10000 / (now - S.said) % 10 : 0, S.media.bad);
        if (S.video && !cpd_car_status(&st)) printf("; chip: %u decoded, %u repeats, %u errors, %u.%u M clocks a picture", st.pictures - st.repeats, st.repeats, st.errors, cpd_avg(&st) / 10, cpd_avg(&st) % 10);
        printf("\n"); S.said = now; S.was = S.media.pictures;
    }
    if (now - S.beat > 30000) {
        S.beat = now; load();
        printf("state: AirPlay %s, paired %s, screen stream %s, %lu pictures, %lu sound packets, network %u frames sent\n", S.connected ? "connected" : "not connected",
               S.pair.nphone ? "yes" : "no", S.media.sc ? "open" : "not open", S.media.pictures, S.media.sound_packets, S.netif->tx_frames);
        if (S.showing) chip_line();
    }
    if (S.gone || (int32_t)(now - S.end) >= 0) S.srv.stop = 1;
}
static void on_connect(void *c, const ip_addr_t *p) { (void)c; S.connected = 1; S.media.phone = *p; printf("DONE: the iPhone reached the AirPlay control server\n"); }
/* What the iPhone asks: method, address, kind and length only, never the content. */
static void airplay_trace(void *t, const struct cp_rtsp_req *q)
{ (void)t; if (strstr(q->uri, "/feedback")) return; printf("AirPlay <= %s %s (%s, %u bytes)\n", q->method, q->uri, q->content_type[0] ? q->content_type : "-", (unsigned)q->body_len); }
/* the link has to be answered while AirPlay runs; and no AirPlay connection after 5 s: the start message once more, three times at most */
static void *serve_iap2(void *x)
{
    static uint8_t b[4096]; uint8_t ses; uint32_t t = sys_now(); int again = 0, bad = 0; (void)x;
    while (!S.quit && bad < 20) {
        uint32_t t0 = sys_now(); int r = cp_iap2_recv(S.link, &ses, b, sizeof b, 500);
        if (r >= 6) { printf("iAP2 <= id 0x%04X (%d bytes)\n", b[4] << 8 | b[5], r); bad = 0; } else if (r < 0) { bad++; usleep(100000); } else if (sys_now() - t0 < 20) usleep(50000);
        if (!S.connected && again < 3 && sys_now() - t > 5000) { t = sys_now(); again++; printf("no AirPlay connection yet: start message again (%d)\n", again); cp_carplay_resend(S.link, &S.to); }
    }
    return 0;
}
static const char *env(const char *n, const char *d) { const char *v = getenv(n); return v && *v ? v : d; }

static void run_airplay(struct cp_netif *netif, struct cp_iap2 *link, struct cp_mfi *mfi)
{
    static char ip[48]; pthread_t th; int started, served = 0, thread = 0, fps = atoi(env("CP_FPS", "25")); const char *dir = env("CP_VIDEO", "");
    memset(&S, 0, sizeof S); load(); S.beat = sys_now(); S.netif = netif; S.link = link; S.end = sys_now() + 1000 * atoi(env("CP_SECONDS", "300"));
    { uint32_t t = sys_now(); if (ap_pair_init(&S.pair, 0, mfi)) { printf("no identity for AirPlay\n"); return; } printf("AirPlay identity made in %u ms\n", (unsigned)(sys_now() - t)); }
    if (*dir) {
        char pl[200], bl[200], de[200]; snprintf(pl, sizeof pl, "%s/cp-chip", dir); snprintf(bl, sizeof bl, "%s/blank25.mp4", dir); snprintf(de, sizeof de, "%s/cpdsp.bin", dir);
        S.video = !cp_vcar_start(pl, bl, "/fs/cp/LIVE.mp4", de, fps); printf("video chip: %s\n", S.video ? "player started" : "NOT started, pictures are only counted");
    }
    airplay_init(&S.ap, "Audi MMI", 800, 480); airplay_set_trace(&S.ap, airplay_trace, 0); ap_media_init(&S.media, &S.pair, picture, 0, apline); airplay_set_session(&S.ap, &S.pair, &S.media.ch, fps, apline);
    if (cp_apserver_start(&S.srv, &S.ap, 7000, session_pump, 0)) { printf("AirPlay control server failed to start\n"); goto out; }
    S.srv.on_connect = on_connect; printf("AirPlay control server listening on [::]:7000.\n");
    /* only now: the start message tells the iPhone the address, the port and who we are */
    snprintf(ip, sizeof ip, "%s", ip6addr_ntoa(netif_ip6_addr(&netif->nif, 0))); S.to.ip6 = ip; S.to.port = 7000; S.to.device_id = S.pair.device; S.to.public_key_hex = S.pair.pub_hex; S.to.source_version = CP_AP_SOURCE_VERSION;
    started = cp_carplay_start(link, &S.to, iap2_trace, 0, 5000);
    printf("CarPlayStartSession: %s\n", started == 0 ? "sent after the iPhone's CarPlayAvailability" : started == 1 ? "sent, but the iPhone never reported CarPlayAvailability" : "FAILED");
    if (started < 0) goto out;
    thread = !pthread_create(&th, 0, serve_iap2, 0);
    while (!S.srv.stop) { int n = cp_apserver_run(&S.srv, 30000); if (n > 0) { served += n; S.connected = 0; printf("AirPlay connection ended after %d requests\n", n); } }
    printf("SESSION: %d requests, paired %s, %lu pictures from the phone, %lu bad, %lu sound packets (not played yet), picture on the screen: %s\n", served, S.pair.nphone ? "yes" : "no", S.media.pictures, S.media.bad, S.media.sound_packets, S.shown ? "yes" : "no");
out:
    if (S.showing) chip_line();
    load(); S.quit = 1; if (thread) pthread_join(th, 0);
    S.media.ch.close(&S.media, 0);
    if (*dir) { cp_vcar_stop(); printf("video chip handed back\n"); }
    cp_apserver_stop(&S.srv); airplay_free(&S.ap);
}

int main(void)
{
    struct cp_usb_cb cb = { logline, 0 };
    struct cp_usb *u = cp_usb_open(&cb, 0);
    struct cp_usb_result res;
    struct cp_usb_mux *mx;
    struct cp_mux_io io;
    struct cp_mux *mux;
    struct lockdown *ld;
    struct pl *record = 0;
    const char *e;
    uint16_t port = 0;
    int ssl = 0, rc = 1;

    puts("If you bought this software, you have been scammed. It is non-commercial and free for everyone.");      /* NOTICE.md: do not remove */
    setvbuf(stdout, 0, _IOLBF, 0);          /* a run that gets stopped keeps its log */
    if (!u) { printf("cp_usb_open failed\n"); return 1; }
    { time_t w = time(0); char b[40]; strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", localtime(&w)); printf("the MMI's clock now: %s (system messages use that one)\n", b); }
    load(); printf("plug in the iPhone...\n");
    if (cp_usb_bring_up(u, 120000, &res) != CP_USB_CARPLAY_READY) { printf("no CarPlay mode in 120 s\n"); goto out; }

    mx = cp_usb_open_usbmux(u, &res, &io);
    if (!mx) { printf("could not open the usbmux bulk pipes\n"); goto out; }
    printf("usbmux pipes open (iface %d)\n", res.usbmux_iface);

    mux = cp_mux_open(&io, 5000);
    ld = mux ? lockdown_open(mux, "MMI CarPlay", 5000) : 0;
    if (!ld) { printf("lockdown did not come up\n"); goto out_mux; }
    printf("lockdown up; accept \"Trust This Computer?\" on the iPhone...\n");

    /* which iPhone and iOS: no name, no serial number */
    { char *m = lockdown_get_value(ld, "ProductType", 5000), *v = lockdown_get_value(ld, "ProductVersion", 5000); printf("PHONE: %s, iOS %s\n", m ? m : "?", v ? v : "?"); free(m); free(v); }

    e = lockdown_pair(ld, "MMI-BUID-0001", &record, 60000);
    if (e) { printf("pair failed: %s\n", e); goto out_ld; }
    printf("paired.\n");

    e = lockdown_start_session(ld, record, 10000);
    if (e) { printf("StartSession failed: %s\n", e); goto out_ld; }
    printf("secure session up.\n");

    if (lockdown_start_service(ld, "com.apple.carkit.service", &port, &ssl, 15000) == 0) {
        struct cp_carkit *ck;
        printf("CarKit service started: port %u (ssl %d)\n", port, ssl);
        /* one mux connection at a time: close lockdown, then open the CarKit channel */
        lockdown_close(ld); ld = 0;
        { int t; for (t = 1, ck = 0; t <= 3 && !ck; t++) { ck = cp_carkit_open(mux, port, ssl, record, 15000); if (!ck) printf("CarKit channel: try %d failed\n", t); } }
        if (ck) {
            struct cp_mfi *mfi = 0;
            struct cp_iap2 *link;
            printf("CarKit channel open%s.\n", ssl ? " (TLS)" : "");
            link = run_iap2(ck, res.net_iface, &mfi);   /* identification + MFi authentication */
            if (link) {
                run_network(u, &res, link, mfi);  /* NCM + lwIP: IPv6 over the link, then AirPlay */
                cp_iap2_close(link);
                cp_mfi_local_free(mfi);
            }
            cp_carkit_close(ck);
            rc = 0;
        } else {
            printf("CarKit channel failed to open\n");
        }
    } else {
        printf("StartService(com.apple.carkit.service) failed\n");
    }

out_ld:
    if (ld) lockdown_close(ld);
out_mux:
    if (mux) cp_mux_free(mux);
    cp_usb_close_usbmux(mx);
    pl_free(record);
out:
    cp_usb_close(u);
    return rc;
}
