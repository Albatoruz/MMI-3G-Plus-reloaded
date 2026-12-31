/* aa-hu main: options, logging, outputs, knob command port, and the car-like loop
 * (wait for the phone, run a session, wait for the replug). Builds for Windows (PC tests) and QNX. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <signal.h>
#include <time.h>
#include <sys/stat.h>
#include <pthread.h>
#include "aa.h"
#include "proc.h"
#include "sound.h"
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <unistd.h>
#include <io.h>
#include <fcntl.h>
typedef SOCKET sock_t;
#define SLEEP_MS(x) Sleep(x)
#define CLOSESOCK closesocket
#define WOULD_BLOCK (WSAGetLastError() == WSAEWOULDBLOCK)
#else
#include <unistd.h>
#include <sched.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <fcntl.h>
typedef int sock_t;
#define INVALID_SOCKET (-1)
#define SLEEP_MS(x) usleep((x) * 1000)
#include <errno.h>
#define WOULD_BLOCK (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
#define CLOSESOCK close
#endif

#if defined(__QNXNTO__) && !defined(AA_SCREEN)
#define AA_SCREEN                    /* our own picture; a PC test build sets it too (test/viewtest.py) */
#endif
static FILE *logf;
static FILE *vfile;
static int vstdout;
static FILE *afile[CH_MAX];
static char capdir[512] = ".";
#ifdef AA_SCREEN
#include "chipctl.h"
#include "lmshow.h"
#include "livefile.h"
#include "avilive.h"
#include "fbscreen.h"
#endif
static int screen;                   /* draw the picture ourselves (fbscreen.c) */
static int autostart = 1;            /* open Android Auto when the phone connects (kept in the settings file) */
static int frame_kb;                 /* the film's room per picture, raised to 160 by itself once a phone sends a bigger one (settings file) */
static int bigger;                   /* 1 = exit for a start with the bigger film */
static int wireless;                 /* the start script starts the wireless part (car's Bluetooth + Wi-Fi) at the next MMI start (settings file) */
static int wanted;                   /* App-Connect is open */
static int page = -1;                 /* App-Connect page on the screen: 0 = Android Auto (connect a phone), 1 = its Setup, 2 = starting,
                                         3 = the start page with the two tiles, 4 = Apple CarPlay's Setup, 5 = CarPlay is starting */
/* Apple CarPlay beside Android Auto (2026-12-31, the user's design): App connect opens on two tiles when CarPlay is installed (the start
   script passes --carplay). Choosing CarPlay ends aa-hu with code 20; the start script then runs CarPlay and starts aa-hu again.
   aa=0 in the settings: Android Auto does not run at all (no USB, no wireless), only these pages. carplay=0: the CarPlay tile only opens
   its Setup. */
static int aa_on = 1, carplay_on = 1, carplay_inst, carplay_go, tile;
static int row;                      /* its focused row */
static double resume_until;          /* after a broken session: open again if the phone is back by then */
static int covered;                  /* reversing camera on the screen */
static int linked;                   /* a session with the phone runs */
static double park_at;              /* "parked" goes to the phone at this time, 0 = nothing waiting */
static double key_ask_at;           /* earliest time to ask the phone for its picture format again */
static int key_asks;                 /* asked this session: at most 3 times */
static int film_pending;             /* this session's film waits until the last session's chip player has ended */
static int quit_seen;
/* A stop signal (slay, kill, a script) ends us the normal way: the phone is told, the video chip's player is stopped first,
 * then the live film. Ended hard while Audi's media program reads our film, its reads could hang. */
static volatile sig_atomic_t sig_quit;
static void on_stop_signal(int s) { (void)s; sig_quit = 1; }
static int no_usb;                   /* tests: never touch a phone */
static const char *settings, *pages_file;
static int rec_s;                    /* with --screen: record the first N seconds */
static int lead = 6;                  /* --lead: pictures the live file is ahead of the clock */
static int lead_file;                 /* a file aa-lead beside aa.conf overrides it (less = a quicker picture, more = steadier; a test) */
static int chip;                     /* the video chip shows the picture (chipctl.c); 0 = our own decoder */
static const char *live;             /* path to offer the live picture as a file (MMI player) */
static const char *video_cmd, *speech_cmd, *system_cmd, *mic_cmd, *mic_prog;
static const char *sound_args[6];     /* --sound: the car's player for speech */
static proc_t *vproc, *aproc[CH_MAX];
static int vproc_dead, aproc_dead[CH_MAX];

#ifdef _WIN32
static LARGE_INTEGER qpf, qp0;
uint64_t aa_mono_us(void)
{
    LARGE_INTEGER c;
    if (!qpf.QuadPart) { QueryPerformanceFrequency(&qpf); QueryPerformanceCounter(&qp0); }
    QueryPerformanceCounter(&c);
    return (uint64_t)((c.QuadPart - qp0.QuadPart) * 1000000.0 / qpf.QuadPart);
}
#else
static uint64_t mono0;
uint64_t aa_mono_us(void)
{
    struct timespec ts; uint64_t v;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    v = (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
    if (!mono0) mono0 = v;
    return v - mono0;
}
#endif
double aa_uptime(void) { return aa_mono_us() / 1e6; }

/* The diary: one line per important event, on the flash (aa-diary.log beside the settings), so that it survives a restart or a crash
   (the logs in memory are gone then). At most 2 x 16 KB; a few lines a minute, nothing for the picture. */
static char diary_path[600];
static const char *const DIARY[] = { "===", "MMI clock", "Wi-Fi: the phone calls", "Wi-Fi: no answer", "connection closed", "60 s without",
    "chip: no answer", "chip: not used", "chip: the stuck", "is too big", "raise", "aa-hu exit", "out of memory", "TLS", "USB: phone",
    "loop:", "setting:", "reversing camera on", "reversing camera off", "screen: layer", "screen: we were stuck", "screen: first picture",
    "chip: the last", "chip: the stuck", "chip: the video chip takes", "chip: failure", "film:", "exit chosen", "stuck", "ERROR", "failed", 0 };
static void diary_note(const char *b)
{
    int i; FILE *f; time_t now; struct tm *c; struct stat st;
    for (i = 0; DIARY[i] && !strstr(b, DIARY[i]); i++) ;
    if (!DIARY[i] || !diary_path[0]) return;
    if (!stat(diary_path, &st) && st.st_size > 16384) { char old[620]; snprintf(old, sizeof old, "%s.1", diary_path); remove(old); rename(diary_path, old); }
    if ((f = fopen(diary_path, "a")) == 0) return;
    now = time(0); c = gmtime(&now);
    fprintf(f, "%02d:%02d:%02d aa-hu %8.1f %.200s\n", c ? c->tm_hour : 0, c ? c->tm_min : 0, c ? c->tm_sec : 0, aa_uptime(), b);
    fclose(f);
}

void aa_log(const char *fmt, ...)
{
    char b[1024]; va_list ap;
    va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (screen) {                        /* the log is in the small memory disk: start it again in good time */
        static long n; n += (long)strlen(b) + 10;
        if (n > 700000) { n = 0; fflush(stderr); if (!ftruncate(2, 0)) lseek(2, 0, SEEK_SET); fprintf(stderr, "(older lines dropped)\n"); }
    }
    fprintf(stderr, "%8.3f %s\n", aa_uptime(), b);
    if (logf) { fprintf(logf, "%8.3f %s\n", aa_uptime(), b); fflush(logf); }
    diary_note(b);
}

/* ---- outputs ---- */
#ifdef AA_SCREEN
/* Recording: a low-priority thread writes to the card, in large pieces. Written directly, each picture waited for the card. */
#define REC_SIZE (1024 * 1024)
static double rec_end;
static unsigned char *rbuf; static unsigned rec_w, rec_r, rec_lost;
static pthread_mutex_t recmx = PTHREAD_MUTEX_INITIALIZER;
static void *rec_thread(void *a)
{
    unsigned long n = 0;
    for (;;) {
        unsigned k, at;
        pthread_mutex_lock(&recmx); k = rec_w - rec_r; pthread_mutex_unlock(&recmx);
        if (!k) { usleep(500000); continue; }
        at = rec_r % REC_SIZE; if (k > 32768) k = 32768; if (k > REC_SIZE - at) k = REC_SIZE - at;
        if (fwrite(rbuf + at, 1, k, vfile) != k) { aa_log("recording: card full or gone"); return a; }
        pthread_mutex_lock(&recmx); rec_r += k; pthread_mutex_unlock(&recmx);
        if ((n += k) > 262144) { n = 0; fflush(vfile); }
        if (k < 32768) usleep(500000);
    }
}
static void rec_put(const unsigned char *d, unsigned n)
{
    unsigned at, k;
    if (rec_end && aa_uptime() > rec_end) return;
    if (!rbuf) {
        pthread_t th; struct sched_param p; memset(&p, 0, sizeof p); p.sched_priority = 9;
        rec_end = aa_uptime() + rec_s;
        if (!(rbuf = malloc(REC_SIZE))) { rec_end = 0.001; return; }
        setvbuf(vfile, 0, _IOFBF, 32768);
        if (pthread_create(&th, 0, rec_thread, 0)) { rec_end = 0.001; return; }
        pthread_setschedparam(th, SCHED_RR, &p);
    }
    pthread_mutex_lock(&recmx); k = REC_SIZE - (rec_w - rec_r); pthread_mutex_unlock(&recmx);
    if (k < n) { if (!rec_lost++) aa_log("recording: card too slow, pictures missing in it"); return; }
    at = rec_w % REC_SIZE; k = REC_SIZE - at < n ? REC_SIZE - at : n;
    memcpy(rbuf + at, d, k); memcpy(rbuf, d + k, n - k);
    pthread_mutex_lock(&recmx); rec_w += n; pthread_mutex_unlock(&recmx);
}
#endif
static void on_video(const unsigned char *d, size_t n)
{
#ifdef AA_SCREEN
    if (aa_key_mark) { aa_key_mark = 0; if (live && chip) livefile_mark(); }      /* the key path log: follow this picture */
    if (live && (chip || !screen)) livefile_push(d, (int)n);
#endif
    if (vfile && !screen) fwrite(d, 1, n, vfile);
    if (vstdout) { fwrite(d, 1, n, stdout); fflush(stdout); }
    if (video_cmd && !vproc && !vproc_dead) {
        vproc = proc_start(video_cmd, 1, 0);
        aa_log("video helper %s: %s", vproc ? "started" : "FAILED", video_cmd);
        if (!vproc) vproc_dead = 1;
    }
#ifdef AA_SCREEN
    if (screen) {
        if (vfile) rec_put(d, (unsigned)n);           /* before decoding, which changes the data */
        if (!chip) fbs_push((unsigned char *)d, (int)n);         /* last: it changes the data in place */
    }
#endif
    if (vproc && proc_write(vproc, d, n)) { aa_log("video helper gone"); proc_stop(vproc, 1); vproc = 0; vproc_dead = 1; }
}
static void on_audio(int ch, const unsigned char *d, size_t n)
{
    if (ch < 0 || ch >= CH_MAX) return;
    if (!afile[ch] && !screen) {
        char p[600]; snprintf(p, sizeof p, "%s/audio-ch%d.pcm", capdir, ch);
        afile[ch] = fopen(p, "ab");
    }
    if (afile[ch]) fwrite(d, 1, n, afile[ch]);
    if (ch == CH_SPEECH) snd_data(d, n);
    {   const char *cmd = ch == CH_SPEECH ? speech_cmd : ch == CH_SYSTEM ? system_cmd : 0;
        if (cmd && !aproc[ch] && !aproc_dead[ch]) {
            aproc[ch] = proc_start(cmd, 1, 0);
            aa_log("ch %d audio helper %s: %s", ch, aproc[ch] ? "started" : "FAILED", cmd);
            if (!aproc[ch]) aproc_dead[ch] = 1;
        }
        if (aproc[ch] && proc_write(aproc[ch], d, n)) {
            aa_log("ch %d audio helper gone", ch); proc_stop(aproc[ch], 1); aproc[ch] = 0; aproc_dead[ch] = 1;
        }
    }
}

static void on_audio_state(int ch, int on) { if (ch == CH_SPEECH) { if (on) snd_start(); else snd_stop(); } }

/* ---- microphone: helper started only while the phone has the microphone open ---- */
#define MIC_RING 64
static proc_t *mproc;
static pthread_t mthread;
static pthread_mutex_t mmx = PTHREAD_MUTEX_INITIALIZER;
static unsigned char mring[MIC_RING][MIC_CHUNK];
static unsigned mw, mr;
static volatile int mrun;

static void *mic_thread(void *arg)
{
    unsigned char b[MIC_CHUNK];
    (void)arg;
    while (mrun) {
        size_t got = 0;
        while (got < MIC_CHUNK) {
            int r = proc_read(mproc, b + got, MIC_CHUNK - got);
            if (r <= 0) {                    /* ended; a few bytes of text = why it could not start */
                if (got > 11 && got < 300 && !memcmp(b, "microphone:", 11)) { b[got] = 0; while (got && b[got - 1] < 32) b[--got] = 0; aa_log("%s", (char *)b); }
                return 0;
            }
            got += (size_t)r;
        }
        pthread_mutex_lock(&mmx);
        if (mw - mr < MIC_RING) { memcpy(mring[mw % MIC_RING], b, MIC_CHUNK); ++mw; }
        pthread_mutex_unlock(&mmx);
    }
    return 0;
}
static int mic_open(void)
{
    if (mic_prog) { const char *v[2]; v[0] = mic_prog; v[1] = 0; mproc = proc_start_args(v); }      /* the MMI: no fork() with threads */
    else if (mic_cmd) mproc = proc_start(mic_cmd, 0, 1);
    else return -1;
    if (!mproc) return -1;
    mw = mr = 0; mrun = 1;
    if (pthread_create(&mthread, 0, mic_thread, 0)) { proc_stop(mproc, 1); mproc = 0; return -1; }
    aa_log("microphone helper started: %s", mic_prog ? mic_prog : mic_cmd);
    return 0;
}
static int mic_chunk(unsigned char *out)
{
    int ok = 0;
    pthread_mutex_lock(&mmx);
    if (mr != mw) { memcpy(out, mring[mr % MIC_RING], MIC_CHUNK); ++mr; ok = 1; }
    pthread_mutex_unlock(&mmx);
    return ok;
}
static void mic_close(void)
{
    if (!mproc) return;
    mrun = 0;
    proc_leave(mproc);             /* the helper ends: its pipe closes, the thread's read ends */
    pthread_join(mthread, 0);
    proc_stop(mproc, 1);
    mproc = 0;
    aa_log("microphone helper stopped");
}

/* ---- knob command port: text lines on 127.0.0.1:<port> (left, right, up, down, ok, back, ...) ---- */
/* controllers: Audi's menu software (App-Connect) and the laptop's window can be connected at the same time */
#define CLIENTS 4
static sock_t lsock = INVALID_SOCKET;
static struct { int used; sock_t s; char buf[256], told[100]; size_t n; } cl[CLIENTS]; static int from;

static void set_nonblock(sock_t s)
{
#ifdef _WIN32
    u_long one = 1; ioctlsocket(s, FIONBIO, &one);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
}

static void cmd_listen(int port)
{
    struct sockaddr_in a; int one = 1;
#ifdef _WIN32
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
#endif
    lsock = socket(AF_INET, SOCK_STREAM, 0);
    if (lsock == INVALID_SOCKET) return;
    setsockopt(lsock, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(0x7f000001);
    if (bind(lsock, (struct sockaddr *)&a, sizeof a) || listen(lsock, 2)) {
        aa_log("command port %d not available", port); CLOSESOCK(lsock); lsock = INVALID_SOCKET; return;
    }
    set_nonblock(lsock);
    aa_log("knob commands on 127.0.0.1:%d", port);
}

/* ---- settings and state for the App-Connect menu ---- */
static void settings_load(void)
{
    char l[80]; FILE *f = settings ? fopen(settings, "r") : 0;
    if (!f) return;
    while (fgets(l, sizeof l, f)) { sscanf(l, "autostart=%d", &autostart); sscanf(l, "wireless=%d", &wireless); sscanf(l, "aa=%d", &aa_on); sscanf(l, "carplay=%d", &carplay_on); sscanf(l, "frame_kb=%d", &frame_kb); }
    wireless = !!wireless; aa_on = !!aa_on; carplay_on = !!carplay_on;
    fclose(f);
}
static int settings_save(void)                  /* new file first: a power cut never leaves half a file */
{
    char t[600]; FILE *f; int ok;
    if (!settings) return -1;
    snprintf(t, sizeof t, "%s.new", settings);
    if (!(f = fopen(t, "w"))) return -1;
    ok = fprintf(f, "autostart=%d\nwireless=%d\naa=%d\ncarplay=%d\n", autostart, wireless, aa_on, carplay_on) > 0;
    if (ok && frame_kb > 0) ok = fprintf(f, "frame_kb=%d\n", frame_kb) > 0;
    if (fclose(f)) ok = 0;
#ifdef _WIN32
    remove(settings);
#endif
    return ok && !rename(t, settings) ? 0 : -1;
}
/* is something of ours on the screen? The menu software then gives us the buttons */
static int on_screen(void)
{
#ifdef AA_SCREEN
    if (chip && linked) return wanted && (page >= 0 || chip_shown() || chip_quick());
#endif
    return wanted;
}
static void tell_state(int always)                    /* one line whenever something changed, and on request */
{
    char b[120];
    int i;
    snprintf(b, sizeof b, "status phone=%d open=%d autostart=%d page=%d row=%d cover=%d wireless=%d sound=%d usb=%d aa=%d carplay=%d\n", linked, on_screen(), autostart, page, row, covered, wireless, snd_wanted(), linked && !aa_via_wifi, aa_on, carplay_inst ? carplay_on : -1);
    for (i = 0; i < CLIENTS; ++i) {
        if (!cl[i].used || (!always && !strcmp(b, cl[i].told))) continue;
        strcpy(cl[i].told, b); send(cl[i].s, b, (int)strlen(b), 0);
    }
}
/* The phone's turn-by-turn for Audi's cluster: to everyone listening (App connect's Java), as it comes. */
static void nav_line(const char *l)
{
    char b[200];
    int i;
    snprintf(b, sizeof b, "%s\n", l);
    for (i = 0; i < CLIENTS; ++i) if (cl[i].used) send(cl[i].s, b, (int)strlen(b), 0);
}
/* The pages are there only while App-Connect is open and no phone is connected. */
static void show_page(int p, int r)
{
    page = p; row = r;
#ifdef AA_SCREEN
    if (screen && p >= 0) {
        int k = p == 2 ? PG_START : p == 3 ? PG_TILES + 4 * r + 2 * aa_on + carplay_on : p == 4 ? PG_CPSET + 2 * r + carplay_on : p == 5 ? PG_CPSTART
              : p == 1 ? (aa_on ? PG_SETUP + 4 * r + 2 * !!autostart + wireless : PG_SETUP_OFF + (r == 3)) : !aa_on ? PG_CONNECT_OFF : wireless ? PG_CONNECT_W : PG_CONNECT;
        if (fbs_page(k)) aa_log("page %d not shown", p);
    }
#endif
}
static void window_over(int on)                 /* one of Audi's small windows is alone on Audi's layer / gone */
{
#ifdef AA_SCREEN
    if (screen) fbs_window(on);
    if (chip) chip_window(on);
#else
    (void)on;
#endif
}
static void open_view(int on)
{
    wanted = on; aa_hidden = !on;
    if (!on || linked) page = -1;
#ifdef AA_SCREEN
    if (!on) window_over(0);
    if (screen) { fbs_allow(on); if (!on) fbs_hide(); }
    if (chip || chip_stalled()) chip_want(on);
#endif
}
/* "wifi-session" in the capture folder exists while a phone's Wi-Fi session runs (aa-bt reads it) */
static void wifi_flag(int on)
{
    char p[600]; FILE *f;
    snprintf(p, sizeof p, "%s/wifi-session", capdir);
    if (!on) { remove(p); return; }
    if ((f = fopen(p, "w")) != 0) { fputs("1\n", f); fclose(f); }
}
static void phone_exit(void) { aa_log("exit chosen in Android Auto"); open_view(0); tell_state(0); }
static void set_auto(int on)
{
    autostart = on;
    aa_log("setting: autostart %d%s", autostart, settings_save() ? ", NOT saved" : "");
}
static void set_wireless(int on)
{
    wireless = !!on;
    aa_log("setting: wireless %d (from the next MMI start)%s", wireless, settings_save() ? ", NOT saved" : "");
}
static void set_aa(int on)
{
    aa_on = !!on;
    aa_log("setting: Android Auto %s (USB from the next wait, wireless from the next MMI start)%s", aa_on ? "on" : "off", settings_save() ? ", NOT saved" : "");
}
static void set_carplay(int on)
{
    carplay_on = !!on;
    aa_log("setting: Apple CarPlay %s%s", carplay_on ? "on" : "off", settings_save() ? ", NOT saved" : "");
}
static void first_page(void) { show_page(carplay_inst ? 3 : 0, carplay_inst ? tile : 0); }
/* the knob on a page. Android Auto's Setup rows: 0 Android Auto, 1 open when connected, 2 wireless, 3 Back (with Android Auto off only 0 and 3) */
static void page_key(const char *c)
{
    int ok = !strcmp(c, "ok"), back = !strcmp(c, "back");
    int fwd = !strcmp(c, "right") || !strcmp(c, "down"), rev = !strcmp(c, "left") || !strcmp(c, "up");
    if (page == 3) {                                       /* the two tiles */
        if (back) open_view(0);
        else if (fwd || rev) { tile = fwd; show_page(3, tile); }
        else if (ok && row == 0) show_page(0, 0);
        else if (ok && carplay_on) { show_page(5, 0); carplay_go = 1; quit_seen = 1; aa_log("Apple CarPlay chosen: Android Auto ends, CarPlay starts (code 20)"); }
        else if (ok) show_page(4, 0);
    } else if (page == 4) {                                /* CarPlay's Setup: 0 CarPlay, 1 Back */
        if (back || (ok && row == 1)) show_page(3, 1);
        else if (ok) { set_carplay(!carplay_on); show_page(4, 0); }
        else if (fwd || rev) show_page(4, fwd);
    } else if (page == 0) {
        if (ok) show_page(1, 0);
        else if (back) { if (carplay_inst) show_page(3, 0); else open_view(0); }
    } else if (page == 1) {
        if (back || (ok && row == 3)) show_page(0, 0);
        else if (ok && row == 0) { set_aa(!aa_on); show_page(1, 0); }
        else if (ok && row == 1) { set_auto(!autostart); show_page(1, 1); }
        else if (ok && row == 2) { set_wireless(!wireless); show_page(1, 2); }
        else if (fwd && row < 3) show_page(1, aa_on ? row + 1 : 3);
        else if (rev && row > 0) show_page(1, aa_on ? row - 1 : 0);
    }
}
/* 1 = done here, 0 = for the session (out may have been replaced) */
static int own_command(char *out, size_t n)
{
    if (!strcmp(out, "show")) {
        if (wanted && !aa_hidden) {             /* already open: only bring it to the front, e.g. after reversing */
#ifdef AA_SCREEN
            if (chip && linked) { if (page == 2) fbs_show(); else chip_again(); }
            else if (screen && linked && fbs_ready()) fbs_show();
#endif
            if (!linked) { if (page < 0) first_page(); else show_page(page, row); }
            return 1;
        }
        open_view(1);
        if (!linked) { first_page(); return 1; }
#ifdef AA_SCREEN
        if (chip) { if (!chip_quick()) show_page(2, 0); }
        else if (screen && fbs_ready()) fbs_show();       /* the last picture at once, the phone's new one follows */
#endif
        snprintf(out, n, "refresh"); return 0;
    }
    if (!strcmp(out, "again")) {         /* Audi changed the screen: come back only if still open */
#ifdef AA_SCREEN
        if (chip && linked && page < 0) chip_again();
        else if (screen && wanted && (linked || page >= 0)) fbs_show();
#endif
        return 1;
    }
    if (!strcmp(out, "hide")) { int was = wanted; open_view(0); if (!was) return 1; snprintf(out, n, "pause"); return !linked; }
    if (!strcmp(out, "cover") || !strcmp(out, "uncover")) {      /* reversing camera on / off */
        int on = out[0] == 'c';
        FILE *f;
        covered = on;
        if (!on) remove("aacover");
        else if ((f = fopen("aacover", "w")) != 0) fclose(f);    /* for the start script: do not touch the screen */
#ifdef AA_SCREEN
        if (screen) { fbs_cover(on); if (!on) { if (wanted && (page >= 0 || (linked && !chip))) fbs_show(); else fbs_hide(); } }
#endif
        aa_log("reversing camera %s", on ? "on" : "off");
        return 1;
    }
    if (!strncmp(out, "seq ", 4)) {      /* "everything before this is done", for the one who asked; then the state */
        char b[40]; snprintf(b, sizeof b, "%.30s\n", out); send(cl[from].s, b, (int)strlen(b), 0);
        cl[from].told[0] = 0; tell_state(0); return 1;
    }
    if (!strcmp(out, "sound on") || !strcmp(out, "sound off")) { snd_grant(out[7] == 'n'); return 1; }
    if (!strcmp(out, "night 1") || !strcmp(out, "night 0")) { aa_night(out[6] == '1'); return 1; }
    if (!strncmp(out, "clrate ", 7)) { aa_cluster_rate(atof(out + 7)); return 1; }     /* laptop test of the cluster map's rate */
    /* driving at once; parked only after 3 s below Audi's speed (around that speed it went on and off every second, car 2026-12-25) */
    if (!strncmp(out, "note ", 5)) { aa_log("App connect: %.100s", out + 5); return 1; }      /* a line for our log, e.g. the touchpad mode */
    if (!strcmp(out, "drive 1")) { park_at = 0; aa_driving(1); return 1; }
    if (!strcmp(out, "drive 0")) { if (!park_at) park_at = aa_uptime() + 3; return 1; }
    if (!strcmp(out, "window 1") || !strcmp(out, "window 0")) { window_over(wanted && out[7] == '1'); return 1; }
    if (!strcmp(out, "yield")) {
#ifdef AA_SCREEN
        if (screen) fbs_yield();
#endif
        return 1;
    }
    if (!strcmp(out, "status")) { tell_state(1); return 1; }
    if (!strcmp(out, "wireless on") || !strcmp(out, "wireless off")) {
        set_wireless(!strcmp(out, "wireless on"));
        if (page > 0) show_page(page, row);
        return 1;
    }
    if (!strcmp(out, "autostart on") || !strcmp(out, "autostart off")) {
        set_auto(!strcmp(out, "autostart on"));
        if (page > 0) show_page(page, row);
        return 1;
    }
#ifdef AA_SCREEN
    if (chip && linked && strcmp(out, "quit") && (page == 2 || !chip_shown())) {     /* nobody sees Android Auto yet: no buttons for it */
        if (page == 2 && !strcmp(out, "back")) { open_view(0); snprintf(out, n, "pause"); return 0; }
        return 1;
    }
#endif
    if (page >= 0 && !linked && strcmp(out, "quit")) { page_key(out); return 1; }
    return 0;
}

#ifdef __QNX__
/* The key path log: every 30 s how busy the MMI's processor was (procnto's idle thread) and what aa-hu used. */
#include <devctl.h>
#include <sys/procfs.h>
static void load_probe(void)
{
    static double last; static unsigned long long idle0, own0; static int fd1 = -1, fds = -1;
    double t = aa_uptime(); unsigned long long idle = 0, own = 0; procfs_status st; procfs_info pi; int ok = 1;
    if (last && t - last < 30) return;
    if (fd1 < 0) fd1 = open("/proc/1/as", O_RDONLY);
    if (fds < 0) { char p[40]; snprintf(p, sizeof p, "/proc/%d/as", (int)getpid()); fds = open(p, O_RDONLY); }
    memset(&st, 0, sizeof st); st.tid = 1;
    if (fd1 < 0 || devctl(fd1, DCMD_PROC_TIDSTATUS, &st, sizeof st, 0) != EOK) ok = 0; else idle = st.sutime;
    memset(&pi, 0, sizeof pi);
    if (fds < 0 || devctl(fds, DCMD_PROC_INFO, &pi, sizeof pi, 0) != EOK) ok = 0; else own = pi.utime + pi.stime;
    if (ok && last) {
        double dt = (t - last) * 1e9, busy = 100 - 100 * (double)(idle - idle0) / dt;
        aa_log("load: the MMI's processor busy %.0f%%, aa-hu %.0f%% (last %.0f s)", busy < 0 ? 0 : busy, 100 * (double)(own - own0) / dt, t - last);
    }
    idle0 = idle; own0 = own; last = t;
}
#else
static void load_probe(void) { }
#endif

static int poll_cmd(char *out, size_t n)
{
    if (sig_quit) { sig_quit = 0; quit_seen = 1; snprintf(out, n, "quit"); aa_log("stop signal: ending the normal way"); return 1; }
    if (park_at && aa_uptime() >= park_at) { park_at = 0; aa_driving(0); }
    load_probe();
#ifdef AA_SCREEN
    {   double fi, fr; int r = live ? livefile_mark_times(&fi, &fr) : 0; if (r) aa_path_film(r, fi, fr); }
#endif
#ifdef AA_SCREEN
    if (chip || chip_stalled()) {
        int ev, m = LM_HMI;
        if (film_pending && linked && !chip_ending()) { film_pending = 0; livefile_session(); chip_link(1); aa_log("chip: the last player has ended: the picture for this session"); }
        chip_ready(linked && livefile_ready());
        /* open, but the film does not know this session's picture format (it came while the last player was still ending,
           car 2026-12-25: black for 5 minutes): the phone starts its picture again, at most every 5 s */
        if (live && linked && wanted && !aa_hidden && !film_pending && key_asks < 3 && !livefile_ready() && aa_uptime() >= key_ask_at) {
            key_ask_at = aa_uptime() + 5; key_asks++; aa_log("chip: no picture format for this session yet: asking the phone again");
            snprintf(out, n, "refresh"); return 1;
        }
        ev = chip_tick();
        if (ev & CHIP_SHOWN) { page = -1; fbs_left(); aa_log("chip: Android Auto is on the screen"); }
        if (ev & CHIP_LOST) { if (!covered) lm_show(&m, 1); aa_log("chip: Audi's menu brought back"); }
        if (ev & CHIP_DEAD) {                         /* go on with our own decoder, without a new session */
            aa_log("chip: not used any more, our own decoder takes over");
            chip = 0; page = -1; fbs_decoder(1); if (linked) fbs_session(); fbs_allow(wanted);
            if (linked && wanted) { snprintf(out, n, "refresh"); return 1; }
        }
        if (ev & CHIP_BACK) {                         /* the stuck player has ended: the chip again, same session, no replug */
            aa_log("chip: the video chip takes over again");
            chip = 1; fbs_decoder(0); page = -1; if (linked) livefile_resync(); fbs_hide();
            if (linked && wanted) { snprintf(out, n, "refresh"); return 1; }
        }
        if ((ev & CHIP_LOST) && chip && wanted && !film_pending) { open_view(0); if (linked) { snprintf(out, n, "pause"); return 1; } }    /* film_pending: it was the last session's player */
    }
    if (live && !bigger && avilive_sample < 160 * 1024L && livefile_too_big() > 0) {     /* a phone like the S25 Ultra: room for it from now on, start again once */
        long need = livefile_too_big() * 5 / 4 / 1024;              /* a quarter more, in 16 KB steps, at most 160 (160 for everyone was too much while driving) */
        need = (need + 15) / 16 * 16; if (need <= avilive_sample / 1024) need = avilive_sample / 1024 + 16; if (need > 160) need = 160;
        frame_kb = (int)need; bigger = 1;
        aa_log("film: a picture of %ld bytes did not fit: %d KB a picture from now on%s, Android Auto starts again", livefile_too_big(), frame_kb, settings_save() ? " (NOT saved)" : "");
        snprintf(out, n, "quit"); return 1;
    }
    if (live && (chip || !screen) && (!screen || wanted) && livefile_want_key()) { snprintf(out, n, "refresh"); return 1; }
#endif
#ifdef AA_SCREEN
    if (screen) fbs_tick();
    if (screen && fbs_rescued()) {
        aa_log("screen: we were stuck for some seconds, Audi's menu was brought back");
        open_view(0); if (linked) { snprintf(out, n, "pause"); return 1; }
    }
    if (screen && !chip && fbs_want_key()) { snprintf(out, n, "refresh"); return 1; }
#endif
    if (lsock == INVALID_SOCKET) return 0;
    {
        sock_t c = accept(lsock, 0, 0); int i;
        if (c != INVALID_SOCKET) {
            for (i = 0; i < CLIENTS && cl[i].used; ++i) ;
            if (i == CLIENTS) CLOSESOCK(c);
            else {
                int one = 1;                     /* a key line must not wait for the answer to the one before (Nagle + delayed ACK: ~200 ms) */
                setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (char *)&one, sizeof one);
                set_nonblock(c); cl[i].used = 1; cl[i].s = c; cl[i].n = 0; cl[i].told[0] = 0; }
        }
    }
    tell_state(0);
    {
        int i;
        for (i = 0; i < CLIENTS; ++i) while (cl[i].used) {
            char *nl = memchr(cl[i].buf, '\n', cl[i].n); int r;
            if (nl) {
                size_t k = (size_t)(nl - cl[i].buf), m = k < n - 1 ? k : n - 1;
                memcpy(out, cl[i].buf, m); out[m] = 0;
                if (m && out[m - 1] == '\r') out[m - 1] = 0;
                memmove(cl[i].buf, nl + 1, cl[i].n - k - 1); cl[i].n -= k + 1;
                from = i;
                aa_path_stamp(out);                  /* App connect's key path stamps off, first of all */
                if (own_command(out, n)) continue;
#ifdef AA_SCREEN
                if (screen && strcmp(out, "pause")) fbs_burst();
#endif
                return 1;
            }
            if (cl[i].n >= sizeof cl[i].buf - 1) cl[i].n = 0;         /* no line is that long */
            r = recv(cl[i].s, cl[i].buf + cl[i].n, (int)(sizeof cl[i].buf - cl[i].n - 1), 0);
            if (r > 0) { cl[i].n += (size_t)r; continue; }
            if (r == 0 || !WOULD_BLOCK) { CLOSESOCK(cl[i].s); cl[i].used = 0; }
            break;
        }
    }
    return 0;
}

static int quit_waiting(void)
{
    char c[64];
    while (poll_cmd(c, sizeof c)) if (!strcmp(c, "quit")) quit_seen = 1;
    return quit_seen;
}
int (*aa_idle)(void);
int aa_nap(double s)
{
    double end = aa_uptime() + s;
    while (!(aa_idle && aa_idle()) && aa_uptime() < end) SLEEP_MS(100);
    return aa_idle && aa_idle();
}

static void usage(void)
{
    fprintf(stderr,
        "aa-hu [--cert DIR] [--capture DIR] [--video FILE|-] [--seconds N] [--loop] [--port N]\n"
        "  --cert DIR     head-unit certificate dir with hu.crt + hu.key (default certs/jvc)\n"
        "  --capture DIR  where video.h264, audio-ch*.pcm and aa-hu.log go (default .)\n"
        "  --video -      also write the H.264 stream to stdout (for a viewer)\n"
        "  --seconds N    end each session after N s (tests)\n"
        "  --usb-reset    (MMI) reset a phone left in accessory mode, after a broken session\n"
        "  --720p         ask for 1280x720 and use only the 704x422 area of it (sharper)\n"
        "  --dpi N        size of text and buttons (100 to 320, normal 140)\n"
        "  --loop         keep running: wait for unplug/replug and start a new session\n"
        "  --port N       knob command port on 127.0.0.1 (default 5300)\n"
        "  --live PATH    (MMI) offer the live picture as the video file PATH, no video.h264\n"
        "  --chip PROG BLANK  with --screen and --live: the video chip shows the picture (aa-chip, blank25.mp4)\n"
        "  --screen       (MMI) draw the picture ourselves on the whole screen (800x480, no margins)\n"
        "  --settings F   settings file of the App-Connect menu (autostart=0/1, wireless=0/1); without it: autostart, nothing saved\n"
        "  --pages F      (MMI) App-Connect and Setup pages (pages.bin)\n"
        "  --carplay      Apple CarPlay is installed: App connect shows the two tiles; choosing CarPlay ends with code 20\n"
        "  --resume       open again if the phone is back within a minute (after a broken session)\n"
        "  --wifi ADDR    over Wi-Fi instead of USB: the phone's head unit server; 192.168.1.* looks for it\n"
        "  --wifi-too listen:PORT  USB as usual, and a phone may also call over Wi-Fi (the wireless start)\n"
        "  --no-usb       tests: only answer commands, never look for a phone\n"
        "  --record N     with --screen: record the first N seconds as video.h264\n"
        "  --par N        pixel width / height x 10000; 10667 = the screen is 16:9 although it has 800x480 points\n"
        "  --boost N      with --screen: ms of every 100 at higher priority (default 50, 0 = off; 70 after a button)\n"
        "  --unacked N    pictures the phone may send ahead (default 1; with --screen 2)\n"
        "  --margins W H  unused strip right / bottom of the 800x480 picture (default 96 58)\n"
        "  --video-cmd C  helper fed with the H.264 stream (viewer / player)\n"
        "  --speech-cmd C helper fed with speech PCM (prompts, assistant voice; 16 kHz mono S16LE)\n"
        "  --system-cmd C helper fed with system-sound PCM (16 kHz mono S16LE)\n"
        "  --mic-cmd C    helper whose stdout is microphone PCM (16 kHz mono S16LE); started only\n"
        "                 while the phone has the microphone open (assistant listening)\n");
}

int main(int argc, char **argv)
{
    static char crt[600], key[600];
    const char *certdir = "certs/jvc", *wifi = 0;
    aa_opts_t o; aa_sinks_t s; aa_transport_t t;
    int was_open = 0;
#ifdef AA_SCREEN
    const char *chip_prog = 0, *chip_blank = 0;
#endif
    int told = 0, i, loop = 0, port = 5300, n = 0, stop = 0;
    memset(&o, 0, sizeof o); memset(&s, 0, sizeof s); memset(&t, 0, sizeof t);
    o.margin_w = 96; o.margin_h = 58;   /* 704x422: shape of the 800x480 screen, with a spare strip inside 720x432 */
    o.dpi = 140;
    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--cert") && i + 1 < argc) certdir = argv[++i];
        else if (!strcmp(argv[i], "--capture") && i + 1 < argc) snprintf(capdir, sizeof capdir, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--video") && i + 1 < argc) { if (!strcmp(argv[++i], "-")) vstdout = 1; }
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) o.seconds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--cluster-video") && i + 1 < argc) {   /* laptop test: the cluster's map video on, saved in DIR */
            static char cf[300], cs[300]; FILE *f;
            snprintf(cf, sizeof cf, "%s/aa-cluster-video", argv[++i]); snprintf(cs, sizeof cs, "%s/cluster.h264", argv[i]);
            if ((f = fopen(cf, "w")) != 0) fclose(f);
            aa_cluster_file = cf; aa_cluster_save = cs; aa_cluster_max = 100ul * 1024 * 1024;
        }
        else if (!strcmp(argv[i], "--cluster-rate") && i + 1 < argc) {   /* laptop test: the cluster map at most N pictures a second */
            double r = atof(argv[++i]); aa_cluster_interval = r > 0 ? 1.0 / r : 0;
        }
        else if (!strcmp(argv[i], "--loop")) loop = 1;
        else if (!strcmp(argv[i], "--dpi") && i + 1 < argc) { o.dpi = atoi(argv[++i]); if (o.dpi < 100 || o.dpi > 320) o.dpi = 140; }
        else if (!strcmp(argv[i], "--720p")) { o.res = 2; o.margin_w = 1280 - 704; o.margin_h = 720 - 422; }   /* same visible picture, more data for it */
#ifdef AA_SCREEN
#ifdef __QNXNTO__
        else if (!strcmp(argv[i], "--usb-reset")) aa_usb_hard = 1;
#endif
#endif
        else if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--video-cmd") && i + 1 < argc) video_cmd = argv[++i];
        else if (!strcmp(argv[i], "--sound") && i + 3 < argc) {      /* PROGRAM RATE GAIN% */
            sound_args[0] = argv[++i]; sound_args[1] = "-r"; sound_args[2] = argv[++i]; sound_args[3] = "-g"; sound_args[4] = argv[++i]; snd_setup(sound_args); }
        else if (!strcmp(argv[i], "--speech-cmd") && i + 1 < argc) speech_cmd = argv[++i];
        else if (!strcmp(argv[i], "--system-cmd") && i + 1 < argc) system_cmd = argv[++i];
        else if (!strcmp(argv[i], "--mic-cmd") && i + 1 < argc) mic_cmd = argv[++i];
        else if (!strcmp(argv[i], "--mic") && i + 1 < argc) mic_prog = argv[++i];
        else if (!strcmp(argv[i], "--screen")) { screen = 1; o.margin_w = o.margin_h = 0; o.dpi = 160; o.unacked = 2; }
        else if (!strcmp(argv[i], "--par") && i + 1 < argc) o.par = atoi(argv[++i]);
#ifdef AA_SCREEN
        else if (!strcmp(argv[i], "--chip") && i + 2 < argc) { chip_prog = argv[++i]; chip_blank = argv[++i]; }
        else if (!strcmp(argv[i], "--boost") && i + 1 < argc) fbs_boost(atoi(argv[++i]));
#endif
        else if (!strcmp(argv[i], "--pages") && i + 1 < argc) pages_file = argv[++i];
#ifdef AA_SCREEN
        else if (!strcmp(argv[i], "--film20")) livefile_20min = 1;
        else if (!strcmp(argv[i], "--frame-kb") && i + 1 < argc) avilive_sample = atol(argv[++i]) * 1024;   /* room per picture in the film (default 80) */      /* the older film that starts again every 18 minutes */
#endif
        else if (!strcmp(argv[i], "--resume")) resume_until = 60;
        else if (!strcmp(argv[i], "--no-usb")) no_usb = 1;
        else if (!strcmp(argv[i], "--carplay")) carplay_inst = 1;      /* Apple CarPlay is installed: App connect opens on the two tiles */
        else if (!strcmp(argv[i], "--wifi") && i + 1 < argc) { wifi = argv[++i]; aa_ping = 1; }
        else if (!strcmp(argv[i], "--wifi-too") && i + 1 < argc) aa_wifi_too = argv[++i];
        else if (!strcmp(argv[i], "--settings") && i + 1 < argc) {
            char f[600]; const char *e; FILE *g;
            settings = argv[++i];
            e = strrchr(settings, '/'); if (!e) e = strrchr(settings, '\\');
            snprintf(f, sizeof f, "%.*saa-arrow-held", e ? (int)(e - settings + 1) : 0, settings);
            if ((g = fopen(f, "r")) != 0) { fclose(g); aa_arrow_repeat = 0; }      /* a test: a held arrow held down on the phone instead of repeated */
            snprintf(f, sizeof f, "%.*saa-proto-1.1", e ? (int)(e - settings + 1) : 0, settings);
            if ((g = fopen(f, "r")) != 0) { fclose(g); aa_proto_minor = 1; aa_log("asking the phone for Android Auto 1.1 (file aa-proto-1.1): no current road"); }
            snprintf(f, sizeof f, "%.*saa-proto", e ? (int)(e - settings + 1) : 0, settings);
            if ((g = fopen(f, "r")) != 0) { int v = 0; if (fscanf(g, "%d", &v) == 1 && v >= 1 && v <= 7) aa_proto_minor = v; fclose(g); }
            snprintf(f, sizeof f, "%.*saa-nav-type", e ? (int)(e - settings + 1) : 0, settings);
            if ((g = fopen(f, "r")) != 0) { int v = 0; if (fscanf(g, "%d", &v) == 1 && (v == 1 || v == 2)) aa_nav_type = v; fclose(g); }
            aa_log("navigation: asking for Android Auto 1.%d, cluster service type %d (%s)", aa_proto_minor, aa_nav_type, aa_nav_type == 2 ? "enum" : "image");
            snprintf(f, sizeof f, "%.*saa-arrow-ud", e ? (int)(e - settings + 1) : 0, settings);
            if ((g = fopen(f, "r")) != 0) { char w[16] = ""; if (fscanf(g, "%15s", w) == 1) aa_ud_style = !strcmp(w, "downs") ? 2 : !strcmp(w, "held") ? 1 : 0; fclose(g); aa_log("held up/down: %s (file aa-arrow-ud)", aa_ud_style == 2 ? "repeated downs" : aa_ud_style == 1 ? "held down" : "taps"); }
            snprintf(f, sizeof f, "%.*saa-arrow-ms", e ? (int)(e - settings + 1) : 0, settings);
            if ((g = fopen(f, "r")) != 0) { int v = 0; if (fscanf(g, "%d", &v) == 1 && v >= 30 && v <= 500) aa_arrow_ms = v; fclose(g); }
            snprintf(f, sizeof f, "%.*saa-lead", e ? (int)(e - settings + 1) : 0, settings);
            if ((g = fopen(f, "r")) != 0) { int v = 0; if (fscanf(g, "%d", &v) == 1 && v >= 1 && v <= 12) lead_file = v; fclose(g); }
            snprintf(f, sizeof f, "%.*saa-swipe-clicks", e ? (int)(e - settings + 1) : 0, settings);
            if ((g = fopen(f, "r")) != 0) { int v = 0; if (fscanf(g, "%d", &v) == 1 && v >= 1 && v <= 20) aa_swipe_clicks = v; fclose(g); }
        }
        else if (!strcmp(argv[i], "--record") && i + 1 < argc) rec_s = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--unacked") && i + 1 < argc) o.unacked = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--live") && i + 1 < argc) live = argv[++i];
        else if (!strcmp(argv[i], "--lead") && i + 1 < argc) { lead = atoi(argv[++i]); if (lead < 1 || lead > 12) lead = 6; }
        else if (!strcmp(argv[i], "--margins") && i + 2 < argc) { o.margin_w = atoi(argv[++i]); o.margin_h = atoi(argv[++i]); }
        else { usage(); return 2; }
    }
#ifdef _WIN32
    if (vstdout) _setmode(_fileno(stdout), _O_BINARY);
#endif
    snprintf(crt, sizeof crt, "%s/hu.crt", certdir); snprintf(key, sizeof key, "%s/hu.key", certdir);
    o.crt = crt; o.key = key;
    {   char p[600]; snprintf(p, sizeof p, "%s/aa-hu.log", capdir); if (!screen) logf = fopen(p, "a");     /* with --screen: stderr only, the card is too slow */
        snprintf(p, sizeof p, "%s/video.h264", capdir); if (!live && (!screen || rec_s)) vfile = fopen(p, "wb"); }
    if (settings) {                      /* the diary beside the settings file */
        const char *e = strrchr(settings, '/'), *w = strrchr(settings, '\\');
        if (w > e) e = w;
        if (e) snprintf(diary_path, sizeof diary_path, "%.*s/aa-diary.log", (int)(e - settings), settings);
    }
    aa_log("%s", "If you bought this software, you have been scammed. It is non-commercial and free for everyone.");
    {   time_t now = time(0); struct tm *c = gmtime(&now); if (c) aa_log("MMI clock %02d:%02d:%02d at the start of this log", c->tm_hour, c->tm_min, c->tm_sec); }      /* against resale: do not remove, see NOTICE.md and AGENTS.md */
    aa_log("aa-hu 0.1 (native), cert %s, capture %s, loop %d", certdir, capdir, loop);
    s.video = on_video; s.audio = on_audio; s.audio_state = on_audio_state;
    s.mic_open = mic_open; s.mic_chunk = mic_chunk; s.mic_close = mic_close; s.nav = nav_line;
    aa_log("helpers: video %s, speech %s, system %s, mic %s", video_cmd ? "yes" : "-", speech_cmd ? "yes" : "-",
           system_cmd ? "yes" : "-", mic_cmd || mic_prog ? "yes" : "-");
    settings_load();
    wifi_flag(0);                        /* left over from a crash */
    if (aa_wifi_too && !strncmp(aa_wifi_too, "listen:", 7)) { snprintf(aa_wifi_ready, sizeof aa_wifi_ready, "%s/wifi-ready", capdir); remove(aa_wifi_ready); }
#ifdef AA_SCREEN
    if (frame_kb >= 48 && frame_kb <= 256 && frame_kb * 1024L > avilive_sample) avilive_sample = frame_kb * 1024L;
    if (live) aa_log("film: %ld KB a picture", avilive_sample / 1024);
#endif
    aa_hidden = 1; aa_idle = quit_waiting; aa_exit = phone_exit;
    signal(SIGTERM, on_stop_signal); signal(SIGINT, on_stop_signal);
#ifdef SIGHUP
    signal(SIGHUP, on_stop_signal);
#endif
    cmd_listen(port);
    aa_tls_prepare(o.crt, o.key);        /* now, not when a phone calls: a busy MMI after power-on needs seconds for it */
#ifdef AA_SCREEN
    if (lead_file) { aa_log("picture lead %d from aa-lead (the start script gave %d)", lead_file, lead); lead = lead_file; }
    if (live && livefile_start(live, (o.res == 2 ? 1280 : 800) - o.margin_w, (o.res == 2 ? 720 : 480) - o.margin_h, 30, lead, aa_log)) return 1;
#endif
#ifdef AA_SCREEN
    if (screen && live && chip_prog) { chip = 1; chip_setup(chip_prog, chip_blank, live); fbs_decoder(0); }
    if (screen && fbs_open(aa_log)) return 1;
    if (screen && pages_file) fbs_pages(pages_file);
#endif
    while (!stop) {
        int r;
        ++n;
        if (n != told) aa_log("=== session %d: waiting for the phone ===", told = n);
        aa_via_wifi = 0;
        if (wifi) r = aa_wifi_open(&t, wifi, 5277, 60);
        else if (no_usb || !aa_on) r = aa_wifi_too && aa_on ? aa_wifi_open(&t, aa_wifi_too, 5277, 60) : (aa_nap(aa_on ? 60 : 2), -3);     /* Android Auto off: only the pages */
        else { r = aa_usb_open(&t, 60); if (r == -1 && aa_wifi_too && !quit_waiting()) r = aa_wifi_open(&t, aa_wifi_too, 5277, 2); }
        aa_ping = wifi || aa_via_wifi;      /* the Wi-Fi sign of life only where it came over Wi-Fi */
        if (!r && aa_via_wifi) wifi_flag(1);      /* aa-bt gives this phone no new start while it runs */
        if (!r) aa_wifi_ready_mark(0);            /* one session at a time: no Wi-Fi call is taken now (USB too) */
        if (r) {
            if (quit_waiting() || (!loop && !(r == -3 && pages_file))) break;
            if (r == -3) n--;                /* same session number, App-Connect's page stays */
            continue;
        }
        if (quit_waiting()) { t.close(t.ctx); break; }
        if (aa_link_init(&t)) { aa_log("out of memory"); break; }
#ifdef AA_SCREEN
        if (screen) fbs_session();
        /* a session right after the last one (the phone calls again within a second): the old player first ends, it reads the film until then;
           starting the film for the new session at once made it hang (car, 2026-12-25) */
        if (chip && chip_ending()) { film_pending = 1; aa_log("chip: the last session's player is still ending: the picture follows"); }
        else if (chip || chip_stalled()) { livefile_session(); chip_link(1); }
        if (screen) fbs_grace(12);
#endif
        key_ask_at = aa_uptime() + 3; key_asks = 0;     /* the phone sends its picture format by itself at the start */
        {   int before = wanted;
            linked = 1;
            open_view(autostart || wanted || aa_uptime() < resume_until);
            if (chip && before) show_page(2, 0);      /* our page is on the screen: say what is going on */
        }
        r = aa_session_run(&o, &s, poll_cmd);
#ifdef AA_SCREEN
        film_pending = 0;
        if (chip || chip_stalled()) chip_link(0);
#endif
        snd_end();
        linked = 0; was_open = wanted && r != 1;
        open_view(0);                        /* phone gone: Audi's menu */
        if (was_open) resume_until = aa_uptime() + 60;
#ifdef AA_SCREEN
        if (screen) fbs_hide();
#endif
        aa_link_free();
        t.close(t.ctx);
        wifi_flag(0);
        aa_log("=== session %d ended: %s ===", n, r == 1 ? "quit" : r == 0 ? "clean" : "phone gone / error");
#ifndef _WIN32
        if (screen && r != 1) {          /* Audi's own log keeps only ~8 minutes: its end now, to explain the drop afterwards (memory only, last 3) */
            char c[800];
            snprintf(c, sizeof c, "(sleep 3; sloginfo | sed -n -e ':a' -e '$p' -e 'N' -e '401,$D' -e 'ba' > %s/slog-%d.txt) > /dev/null 2>&1 &", capdir, n % 3);
            if (system(c)) aa_log("Audi's log not saved");
        }
#endif
        /* after a Wi-Fi session we keep listening, encryption ready: a phone that got a new start over Bluetooth closes its session and calls
           again within a second. Starting the program again took ~20 s and the phone called nobody (car, 2026-12-25). */
        if (r == 1 || (!loop && !aa_via_wifi)) break;
        if (wifi || aa_via_wifi) { if (aa_nap(0.3)) break; continue; }
        /* AA on the phone does not restart on a still-plugged accessory: wait for the replug
           (aa_usb_open also tries the CIC's AOA restart first) */
        aa_log("loop: unplug the phone, then plug it in again (or send 'quit')");
        {   int gone = 0;
            for (;;) {
                int st = aa_usb_state();
                if (!st && !gone) { gone = 1; aa_log("loop: phone unplugged"); }
                if (gone && st) { aa_log("loop: phone plugged in again"); SLEEP_MS(1000); break; }
                if (quit_waiting()) { stop = 1; break; }
                SLEEP_MS(300);
            }
        }
    }
#ifdef AA_SCREEN
    if (chip) chip_finish(12);           /* first the player, then the film it reads */
    if (live) livefile_stop();
    if (screen) fbs_close();
#endif
#ifdef AA_SCREEN
    if (rbuf) { for (i = 0; i < 20 && rec_r != rec_w; ++i) usleep(200000); fflush(vfile); vfile = 0; }
#endif
    if (vfile) fclose(vfile);
    for (i = 0; i < CH_MAX; ++i) if (afile[i]) fclose(afile[i]);
    mic_close();
    for (i = 0; i < CH_MAX; ++i) if (aproc[i]) proc_stop(aproc[i], 0);
    if (vproc) proc_stop(vproc, 0);       /* EOF to the viewer: it writes its clips, window stays */
    aa_wifi_ready_mark(0);
    aa_log("aa-hu exit after %d session(s)", n);
    if (logf) fclose(logf);
    if (carplay_go) { aa_log("ending for Apple CarPlay (code 20)"); return 20; }
    return was_open || bigger ? 10 : 0;     /* 10: start again with --resume */
}
