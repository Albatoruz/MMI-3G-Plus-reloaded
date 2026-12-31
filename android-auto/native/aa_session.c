/* One Android Auto session: version, TLS, service discovery, channels, video/audio, knob input.
 * Same behaviour and log lines as aa-carplay/pc/hu.py (proven against a real phone). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "aa.h"

enum { M_VER_REQ = 1, M_VER_RESP = 2, M_SSL = 3, M_AUTH = 4, M_SD_REQ = 5, M_SD_RESP = 6,
       M_CH_OPEN_REQ = 7, M_CH_OPEN_RESP = 8, M_PING_REQ = 0x0b, M_PING_RESP = 0x0c,
       M_NAV_FOCUS_REQ = 0x0d, M_NAV_FOCUS_RESP = 0x0e, M_SHUTDOWN_REQ = 0x0f, M_SHUTDOWN_RESP = 0x10,
       M_VOICE = 0x11, M_AUDIO_FOCUS_REQ = 0x12, M_AUDIO_FOCUS_RESP = 0x13 };
enum { AV_MEDIA_TS = 0x0000, AV_MEDIA = 0x0001, AV_SETUP_REQ = 0x8000, AV_START = 0x8001, AV_STOP = 0x8002,
       AV_SETUP_RESP = 0x8003, AV_ACK = 0x8004, MIC_REQ = 0x8005, MIC_RESP = 0x8006,
       AV_FOCUS_REQ = 0x8007, AV_FOCUS_IND = 0x8008,
       SENSOR_START_REQ = 0x8001, SENSOR_START_RESP = 0x8002, SENSOR_EVENT = 0x8003,
       INPUT_EVENT = 0x8001, INPUT_BINDING_REQ = 0x8002, INPUT_BINDING_RESP = 0x8003 };
enum { KEY_HOME = 3, KEY_BACK = 4, KEY_UP = 19, KEY_DOWN = 20, KEY_LEFT = 21, KEY_RIGHT = 22,
       KEY_CENTER = 23, KEY_SEARCH = 84, KEY_PLAYPAUSE = 85, KEY_NEXT = 87, KEY_PREV = 88,
       KEY_ROTARY = 65536, KEY_MEDIA = 65537, KEY_NAVIGATION = 65538, KEY_TEL = 65540 };

static const aa_opts_t *O;
static const aa_sinks_t *S;
static unsigned sess_id[CH_MAX];
static unsigned long vmsgs, vbytes;
static double t0;
static int ended;
static int mic_on, mic_unacked, mic_max_unacked = 2;
static unsigned long mic_sent;

static int send_pb(int ch, int id, const pb_t *p) { return aa_send(ch, id, p->b, p->n, 0); }

const char *aa_cluster_file = "/mnt/efs-persist/mmi3gplus/aa-cluster-video";
const char *aa_cluster_save = "/fs/tmpfs/aa/cluster.h264";
unsigned long aa_cluster_max = 3ul * 1024 * 1024;   /* how much of the cluster video is kept (the laptop test keeps more) */
double aa_cluster_interval = 0;   /* > 0: the cluster map at most one picture per this many seconds (we hold the phone's confirmation) */
static int cl_ack_due; static uint64_t cl_ack_sess; static double cl_ack_last;
static int cluster_on;                  /* this session: the cluster's map video offered to the phone */
static unsigned long cl_frames, cl_bytes, cl_saved;
static double cl_t0;

static void sd_response(void)
{
    pb_t sd, ch, sub, cfg, item, ins, ui;
    static const unsigned keys[] = {3, 4, 19, 20, 21, 22, 23, 65536, 65537, 65538, 65540, 84, 85, 87, 88, 126, 127};   /* 65537 media, 65538 navigation, 65540 phone */
    unsigned i;
    pb_init(&sd);
    /* sensors: DRIVING_STATUS (13), NIGHT_MODE (10) */
    pb_init(&ch); pb_init(&sub); pb_init(&item);
    pb_u(&item, 1, 13); pb_msg(&sub, 1, &item);
    pb_init(&item); pb_u(&item, 1, 10); pb_msg(&sub, 1, &item);
    pb_u(&ch, 1, CH_SENSOR); pb_msg(&ch, 2, &sub); pb_msg(&sd, 1, &ch);
    /* video: 800x480 (1), 30 fps (2), margins, dpi, UI area in the top-left corner */
    pb_init(&ch); pb_init(&sub); pb_init(&cfg); pb_init(&ins); pb_init(&ui);
    pb_u(&cfg, 1, O->res == 2 ? 2 : 1); pb_u(&cfg, 2, 2); pb_u(&cfg, 3, (unsigned)O->margin_w); pb_u(&cfg, 4, (unsigned)O->margin_h);
    pb_u(&cfg, 5, (unsigned)O->dpi);
    if (O->par) pb_u(&cfg, 8, (unsigned)O->par);        /* pixel_aspect_ratio_e4 */
    pb_u(&ins, 2, (unsigned)O->margin_h); pb_u(&ins, 4, (unsigned)O->margin_w);
    pb_msg(&ui, 1, &ins); pb_msg(&cfg, 11, &ui);
    pb_u(&sub, 1, 3); pb_msg(&sub, 4, &cfg); pb_u(&sub, 5, 1);
    pb_u(&ch, 1, CH_VIDEO); pb_msg(&ch, 3, &sub); pb_msg(&sd, 1, &ch);
    /* input: rotary + DPAD + media keys, no touch screen */
    pb_init(&ch); pb_init(&sub);
    for (i = 0; i < sizeof keys / sizeof keys[0]; ++i) pb_u(&sub, 1, keys[i]);
    {   FILE *cf = fopen(aa_cluster_file, "r"); cluster_on = cf != 0; if (cf) fclose(cf); }
    if (cluster_on) pb_u(&sub, 5, 0);                 /* this input is the main screen's (display 0) */
    pb_u(&ch, 1, CH_INPUT); pb_msg(&ch, 4, &sub); pb_msg(&sd, 1, &ch);
    if (cluster_on) {
        /* the cluster's map: a second video sink, display 1 of type 1 (cluster), 800x480 30 fps, and its input (display 1) */
        pb_init(&ch); pb_init(&sub); pb_init(&cfg);
        pb_u(&cfg, 1, 1); pb_u(&cfg, 2, 2); pb_u(&cfg, 3, 0); pb_u(&cfg, 4, 0); pb_u(&cfg, 5, 160);
        pb_u(&sub, 1, 3); pb_msg(&sub, 4, &cfg); pb_u(&sub, 5, 1); pb_u(&sub, 6, 1); pb_u(&sub, 7, 1);
        pb_u(&ch, 1, CH_CLUSTER); pb_msg(&ch, 3, &sub); pb_msg(&sd, 1, &ch);
        pb_init(&ch); pb_init(&sub);
        pb_u(&sub, 1, 23); pb_u(&sub, 1, 65536); pb_u(&sub, 5, 1);
        pb_u(&ch, 1, CH_CINPUT); pb_msg(&ch, 4, &sub); pb_msg(&sd, 1, &ch);
        cl_frames = cl_bytes = cl_saved = 0; cl_t0 = 0;
        aa_log("cluster: the cluster's map video offered to the phone (display 1, 800x480)");
    }
    /* audio over USB: speech (prompts, assistant voice) + system sounds, 16 kHz mono PCM.
     * The phone refuses a head unit without them (2026-12-22). Music stays on Bluetooth. */
    for (i = 0; i < 2; ++i) {
        pb_init(&ch); pb_init(&sub); pb_init(&cfg);
        pb_u(&cfg, 1, 16000); pb_u(&cfg, 2, 16); pb_u(&cfg, 3, 1);
        pb_u(&sub, 1, 1); pb_u(&sub, 2, i == 0 ? 1 : 2); pb_msg(&sub, 3, &cfg); pb_u(&sub, 5, 1);
        pb_u(&ch, 1, i == 0 ? CH_SPEECH : CH_SYSTEM); pb_msg(&ch, 3, &sub); pb_msg(&sd, 1, &ch);
    }
    /* navigation status: turn, road and distance for Audi's cluster. 500 ms at most, the image variant (100x100, 16 bit)
     * as Google's desktop head unit offers it; we use only the text and numbers. */
    pb_init(&ch); pb_init(&sub); pb_init(&cfg);
    pb_u(&sub, 1, 500); pb_u(&sub, 2, (unsigned)aa_nav_type);     /* 1 = image (as Google's desktop head unit), 2 = enum: file aa-nav-type */
    pb_u(&cfg, 1, 100); pb_u(&cfg, 2, 100); pb_u(&cfg, 3, 16); pb_msg(&sub, 3, &cfg);
    pb_u(&ch, 1, CH_NAV); pb_msg(&ch, 8, &sub); pb_msg(&sd, 1, &ch);
    /* microphone descriptor (requests refused in this first native version) */
    pb_init(&ch); pb_init(&sub); pb_init(&cfg);
    pb_u(&cfg, 1, 16000); pb_u(&cfg, 2, 16); pb_u(&cfg, 3, 1);
    pb_u(&sub, 1, 1); pb_msg(&sub, 2, &cfg); pb_u(&sub, 3, 1);
    pb_u(&ch, 1, CH_MIC); pb_msg(&ch, 5, &sub); pb_msg(&sd, 1, &ch);
    pb_str(&sd, 2, "MMI3G"); pb_str(&sd, 3, "A8 D4"); pb_str(&sd, 4, "2011"); pb_str(&sd, 5, "0000000001");
    pb_u(&sd, 6, 0);
    pb_str(&sd, 7, "MMI lab"); pb_str(&sd, 8, "aa-hu native"); pb_str(&sd, 9, "1"); pb_str(&sd, 10, "0.1");
    pb_u(&sd, 11, 0); pb_u(&sd, 12, 0);
    send_pb(CH_CONTROL, M_SD_RESP, &sd);
    aa_log("tx SERVICE_DISCOVERY_RESPONSE %u bytes (margins %dx%d -> UI %dx%d, dpi %d, pixel shape %d)", (unsigned)sd.n,
           O->margin_w, O->margin_h, (O->res == 2 ? 1280 : 800) - O->margin_w, (O->res == 2 ? 720 : 480) - O->margin_h, O->dpi, O->par);
}

volatile int aa_hidden;
void (*aa_exit)(void);
static void focus(int mode) { pb_t p; pb_init(&p); pb_u(&p, 1, (unsigned)mode); pb_u(&p, 2, 0); send_pb(CH_VIDEO, AV_FOCUS_IND, &p); }

static int driving, drive_running;
static void sensor_events(void)
{
    pb_t ev, s; pb_init(&ev); pb_init(&s);
    pb_u(&s, 1, driving ? 31u : 0u); pb_msg(&ev, 13, &s);      /* 31 = all restrictions, 0 = none (parked) */
    send_pb(CH_SENSOR, SENSOR_EVENT, &ev);
    aa_log("tx sensor event: driving status %s", driving ? "restricted (driving)" : "unrestricted (parked)");
}
void aa_driving(int on)
{
    on = !!on;
    if (on == driving) return;
    driving = on;
    if (drive_running) sensor_events();
}

static int night, running;
static void night_event(void)
{
    pb_t ev, s; pb_init(&ev); pb_init(&s);
    pb_u(&s, 1, (unsigned)night); pb_msg(&ev, 10, &s);
    send_pb(CH_SENSOR, SENSOR_EVENT, &ev);
    aa_log("tx sensor event: %s", night ? "night" : "day");
}
void aa_night(int on)
{
    on = !!on;
    if (on == night) return;
    night = on;
    if (running) night_event();
}

static void send_key(int code)
{
    int down;
    for (down = 1; down >= 0; --down) {
        pb_t ev, outer, key;
        pb_init(&ev); pb_init(&outer); pb_init(&key);
        pb_u(&ev, 1, (uint32_t)(aa_mono_us() & 0xffffffffu));
        pb_u(&key, 1, (unsigned)code); pb_u(&key, 2, (unsigned)down); pb_u(&key, 3, 0); pb_u(&key, 4, 0);
        pb_msg(&outer, 1, &key); pb_msg(&ev, 4, &outer);
        send_pb(CH_INPUT, INPUT_EVENT, &ev);
    }
}

/* one half of a key: down (1) or up (0), for an arrow that is really held */
static void send_key_long(int code, int down, int longpress)
{
    pb_t ev, outer, key;
    pb_init(&ev); pb_init(&outer); pb_init(&key);
    pb_u(&ev, 1, (uint32_t)(aa_mono_us() & 0xffffffffu));
    pb_u(&key, 1, (unsigned)code); pb_u(&key, 2, (unsigned)down); pb_u(&key, 3, 0); pb_u(&key, 4, (unsigned)longpress);
    pb_msg(&outer, 1, &key); pb_msg(&ev, 4, &outer);
    send_pb(CH_INPUT, INPUT_EVENT, &ev);
}

static void send_key_state(int code, int down) { send_key_long(code, down, 0); }

static void send_rotary(int delta)
{
    pb_t ev, outer, rel;
    pb_init(&ev); pb_init(&outer); pb_init(&rel);
    pb_u(&ev, 1, (uint32_t)(aa_mono_us() & 0xffffffffu));
    pb_u(&rel, 1, KEY_ROTARY); pb_s32(&rel, 2, delta);
    pb_msg(&outer, 1, &rel); pb_msg(&ev, 6, &outer);
    send_pb(CH_INPUT, INPUT_EVENT, &ev);
}

/* How long a button takes to show on the screen: from the key to the first picture clearly bigger than the pictures just before it.
 * (The phone keeps sending pictures of a few hundred bytes while nothing changes, car 2026-12-26: a fixed size limit missed almost all.)
 * Pictures during the 0.3 s before the key give the base; "changed" = more than twice the biggest of them plus 300 bytes. */
static double key_at, win_at;
static size_t win_max, key_base;
static char key_what[16];

/* The key path log (docs/NEXT-SESSION.md, issue 2): App connect adds " ~w<Audi's event time> e<its hook> q<queued> @<written>"
 * (wall clock, ms) to a key's line; we strip it and time each step: Audi -> App connect's hook -> its queue -> its socket -> us ->
 * the phone -> the changed picture -> into our film -> read by Audi's player. One "path" line per key, a summary every minute. */
int aa_key_mark;                                     /* main: follow the next picture into the film (it is the changed one) */
static int st_have; static double st_audi, st_hook, st_queue, st_wire, st_rx;
static double ph_audi, ph_hook, ph_queue, ph_wire, ph_ours;   /* of the key being measured */
#define PN 7
static const char *pnames[PN] = { "Audi", "App connect", "its queue", "to us", "ours", "phone", "film + Audi's player" };
static double pv[PN][64]; static int pc[PN]; static double psum_at;
static double wall_ms(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
static void padd(int i, double v) { if (v >= 0 && v < 60000) { pv[i][pc[i] % 64] = v; pc[i]++; } }
static int dcmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static void psummary(void)
{
    char s[700]; int i, n = 0, m; double v[64];
    if (aa_uptime() - psum_at < 60) return;
    psum_at = aa_uptime();
    n = snprintf(s, sizeof s, "path summary (middle of the last up to 64 keys):");
    for (i = 0; i < PN; i++) {
        m = pc[i] < 64 ? pc[i] : 64; if (!m) continue;
        memcpy(v, pv[i], sizeof(double) * (size_t)m); qsort(v, (size_t)m, sizeof(double), dcmp);
        n += snprintf(s + n, sizeof s - (size_t)n, " %s %.0f ms (%d)%s", pnames[i], v[m / 2], m, i < PN - 1 ? "," : "");
        if (n >= (int)sizeof s) break;
    }
    aa_log("%s", s);
}
void aa_path_stamp(char *c)
{
    char *t = strstr(c, " ~w"); double w = 0, e = 0, q = 0, a = 0, rx;
    if (!t) return;
    rx = wall_ms();
    sscanf(t, " ~w%lf e%lf q%lf @%lf", &w, &e, &q, &a); *t = 0;
    st_have = 1; st_rx = aa_uptime();
    st_audi = w > 0 && e >= w && e - w < 60000 ? e - w : -1;         /* Audi's event time on the same clock? else unknown */
    st_hook = q - e; st_queue = a > 0 ? a - q : -1; st_wire = rx - (a > 0 ? a : q);
}
static void key_sent(const char *what)
{
    if (key_at) { st_have = 0; return; }             /* one measurement at a time */
    key_at = aa_uptime(); key_base = win_max; snprintf(key_what, sizeof key_what, "%s", what);
    if (st_have) { ph_audi = st_audi; ph_hook = st_hook; ph_queue = st_queue; ph_wire = st_wire; ph_ours = (key_at - st_rx) * 1000; }
    else ph_audi = ph_hook = ph_queue = ph_wire = ph_ours = -1;
    st_have = 0;
}
static char film_what[16];
void aa_path_film(int r, double in_ms, double rd_ms)
{
    if (r == 1) { aa_log("path %s: into our film after %.0f ms, read by Audi's player after %.0f ms", film_what, in_ms, rd_ms); padd(6, rd_ms); }
    else if (r == 2) aa_log("path %s: %s", film_what, in_ms < 0 ? "the picture never reached our film (dropped or jumped over)"
                                                                 : "into our film, but not read by Audi's player within 3 s");
}
static void key_picture(size_t n)
{
    double t = aa_uptime();
    if (key_at) {
        if (n > 2 * key_base + 300) {
            if (ph_hook >= 0) {
                aa_log("path %s: Audi %s, App connect %.0f ms, its queue %.0f ms, to us %.0f ms, ours %.0f ms, phone %.0f ms", key_what,
                       ph_audi < 0 ? "?" : (snprintf(film_what, sizeof film_what, "%.0f ms", ph_audi), film_what), ph_hook, ph_queue, ph_wire, ph_ours,
                       (t - key_at) * 1000);
                padd(0, ph_audi); padd(1, ph_hook); padd(2, ph_queue); padd(3, ph_wire); padd(4, ph_ours);
            }
            padd(5, (t - key_at) * 1000); psummary();
            snprintf(film_what, sizeof film_what, "%s", key_what); aa_key_mark = 1;
            aa_log("button %s: the picture changed after %.0f ms (%u bytes, before it up to %u)", key_what, (t - key_at) * 1000, (unsigned)n, (unsigned)key_base); key_at = 0; }
        else if (t - key_at > 2) { aa_log("button %s: no clearly bigger picture within 2 s (before it up to %u bytes)", key_what, (unsigned)key_base); key_at = 0; }
    }
    if (t - win_at > 0.3) { win_at = t; win_max = n; } else if (n > win_max) win_max = n;
}

/* The touchpad (A8), learned in the car 2026-12-26: the press has a position (about 0..255 each way), the release has none (32767),
 * pressing near an edge makes the pad send its own direction key (it reaches us as the joystick), and while the finger slides the
 * pad may report moves ("padmove X Y"). So: sliding up or down turns Android Auto's knob (like a BMW touch controller), a double
 * tap selects, a single tap does nothing (a resting finger gave many), and a touch that the pad already turned into a direction
 * does nothing more. Every touch and the moves are logged to tune it. */
#define PAD_STEP 28                         /* pad units per knob step (the pad is about 256 high) */
static int pad_lasty = -1, pad_acc, pad_moves;
static void touchpad_move(const char *c)
{
    int x, y;
    if (sscanf(c, "padmove %d %d", &x, &y) != 2 || x >= 30000 || y >= 30000) return;
    if (pad_lasty >= 0) {
        pad_acc += y - pad_lasty;
        while (pad_acc >= PAD_STEP) { pad_acc -= PAD_STEP; send_rotary(1); key_sent("pad down"); }
        while (pad_acc <= -PAD_STEP) { pad_acc += PAD_STEP; send_rotary(-1); key_sent("pad up"); }
    }
    pad_lasty = y; pad_moves++;
}
/* A lit arrow pressed: the pad's own direction signal moves (held: repeats, see hold()); this tap then does nothing more.
 * Otherwise a tap = an arrow key by where it was: the left, right, top or bottom part of the pad, the middle = select (user 2026-12-26: "like
 * arrow keys"). The pad's own direction signal is not used then (App connect holds it back while a finger is on the pad). The pad's size
 * is learned from the presses (about 40..230 each way in the car); a fifth around the middle counts as the middle. */
static int pad_lo[2] = {40, 37}, pad_hi[2] = {231, 209};
static double mid_tap_at;
static void touchpad(const char *c)
{
    int x1, y1, x2, y2, ms, joy = 0, n, cx, cy, hx, hy, dx, dy;
    const char *what = "nothing";
    n = sscanf(c, "pad %d %d %d %d %d %d", &x1, &y1, &x2, &y2, &ms, &joy);
    if (n < 5) { aa_log("touchpad: bad line '%s'", c); return; }
    if (x1 >= 0 && x1 < 30000 && y1 >= 0 && y1 < 30000) {
        if (x1 < pad_lo[0]) pad_lo[0] = x1;
        if (x1 > pad_hi[0]) pad_hi[0] = x1;
        if (y1 < pad_lo[1]) pad_lo[1] = y1;
        if (y1 > pad_hi[1]) pad_hi[1] = y1;
    }
    cx = (pad_lo[0] + pad_hi[0]) / 2; cy = (pad_lo[1] + pad_hi[1]) / 2;
    hx = (pad_hi[0] - pad_lo[0]) / 2; hy = (pad_hi[1] - pad_lo[1]) / 2;
    dx = x1 - cx; dy = y1 - cy;
    if (joy) what = "nothing more (a lit arrow: it moved while held)";
    else if (pad_moves > 1) what = "nothing (it was a slide: the knob turned)";
    else if (ms > 900 || x1 >= 30000) what = "nothing (a long touch)";
    else if ((dx < 0 ? -dx : dx) * 5 < hx * 2 && (dy < 0 ? -dy : dy) * 5 < hy * 2) {
        /* the middle: select only on a double tap. The pad gives no movement in this mode, so a swipe arrives as a tap where it
           began, and a single tap in the middle turned swipes into "select" (car 2026-12-26) */
        double t = aa_uptime();
        if (mid_tap_at && t - mid_tap_at < 0.6) { what = "ok (double tap in the middle)"; send_key(KEY_CENTER); key_sent("pad ok"); mid_tap_at = 0; }
        else { what = "nothing yet (one tap in the middle; a second one selects)"; mid_tap_at = t; }
    }
    else if ((dx < 0 ? -dx : dx) * hy >= (dy < 0 ? -dy : dy) * hx) { what = dx > 0 ? "dright" : "dleft"; send_key(dx > 0 ? KEY_RIGHT : KEY_LEFT); key_sent(what); }
    else { what = dy > 0 ? "down" : "up"; send_key(dy > 0 ? KEY_DOWN : KEY_UP); key_sent(what); }
    aa_log("touchpad: tap at (%d,%d), pad %d..%d x %d..%d, %d ms, %d moves%s -> %s", x1, y1, pad_lo[0], pad_hi[0], pad_lo[1], pad_hi[1], ms, pad_moves,
           joy ? ", the pad sent its own direction too" : "", what);
    pad_lasty = -1; pad_acc = 0; pad_moves = 0;
}

/* An arrow held (the touchpad's lit arrows, the knob pushed sideways): one step at once, then again after 0.3 s and every 0.1 s
 * until "hold end" (user 2026-12-26: "smooth and natural"). Stops by itself after 8 s if the end got lost. */
/* Repeated taps by default: one step at once, again after 0.25 s, then every 0.08 s. Held down on the phone (aa_arrow_repeat 0) was
 * tried: Waze's free view did not pan at all while a key was held (car 2026-12-26). */
int aa_arrow_repeat = 1;
static int hold_key, hold_down;
static double hold_next, hold_stop;
int aa_ud_style = 0, aa_arrow_ms = 80;
static int hold_downs;
static void hold_release(void) { if (hold_down) { send_key_state(hold_key, 0); hold_down = 0; } if (hold_key) aa_log("held arrow: let go"); hold_key = 0; hold_downs = 0; }
/* Held up/down (car 2026-12-26: in Waze's free view they stopped after a second as taps, left/right did not): file aa-arrow-ud =
 * "taps" (default, as left/right), "downs" (one key down, then repeated downs marked as a long press, the key up at the end: as a
 * real keyboard repeats) or "held" (one down, one up at the end). aa-arrow-ms = the repeat interval (default 80). */
static void hold(const char *c)
{
    static const struct { const char *name; int key; } k[] = {{"up", KEY_UP}, {"down", KEY_DOWN}, {"dleft", KEY_LEFT}, {"dright", KEY_RIGHT}};
    unsigned i; double t = aa_uptime();
    hold_release();
    for (i = 0; i < sizeof k / sizeof k[0]; i++)
        if (!strcmp(c + 5, k[i].name)) {
            hold_key = k[i].key; hold_stop = t + 15; key_sent(k[i].name); hold_downs = 0;
            if (aa_arrow_repeat && i < 2 && aa_ud_style == 2) { send_key_state(hold_key, 1); hold_down = 1; hold_downs = 1; hold_next = t + 0.25; aa_log("input %s (held: repeated downs)", k[i].name); }
            else if (aa_arrow_repeat && i < 2 && aa_ud_style == 1) { send_key_state(hold_key, 1); hold_down = 1; aa_log("input %s (held down)", k[i].name); }
            else if (aa_arrow_repeat) { send_key(hold_key); hold_next = t + 0.25; aa_log("input %s (held: repeats)", k[i].name); }
            else { send_key_state(hold_key, 1); hold_down = 1; aa_log("input %s (held down)", k[i].name); }
        }
}
static void hold_tick(void)
{
    double t;
    if (!hold_key) return;
    t = aa_uptime();
    if (t >= hold_stop) { hold_release(); aa_log("held arrow: no end after 15 s, let go"); return; }
    if (hold_downs && t >= hold_next) { send_key_long(hold_key, 1, 1); hold_next = t + aa_arrow_ms / 1000.0; return; }
    if (aa_arrow_repeat && !hold_down && t >= hold_next) { send_key(hold_key); hold_next = t + aa_arrow_ms / 1000.0; }
}

/* The touchpad in mode 16 (XY encoder): a swipe comes as turns of two knobs, x and y, with clicks (car 2026-12-26: key 64 = x,
 * direction 0 = to the right; key 65 = y, direction 0 = down). Both are arrow steps (up/down as the knob did not pan Waze's free
 * view), one step for two clicks, at most 6, and sent one every 60 ms instead of all at once (smoother, car 2026-12-26: "yanky"). */
int aa_swipe_clicks = 3;                    /* one step for three clicks, at most 4 a swipe (2 was too sensitive, car 2026-12-26) */
static int pace_key, pace_left;
static double pace_next;
/* a new cluster rate during a session (laptop test; the window of 1 stays as it was set at the start) */
void aa_cluster_rate(double r)
{
    aa_cluster_interval = r > 0 ? 1.0 / r : 0;
    aa_log("cluster: rate %.1f a second from picture %lu", r, cl_frames + 1);
}

/* the cluster map's held confirmation: sent once its interval has passed, so the phone makes the next picture then */
static void cluster_tick(void)
{
    pb_t r;
    if (!cl_ack_due || aa_uptime() < cl_ack_last + aa_cluster_interval) return;
    pb_init(&r); pb_u(&r, 1, cl_ack_sess); pb_u(&r, 2, 1); send_pb(CH_CLUSTER, AV_ACK, &r);
    cl_ack_due = 0; cl_ack_last = aa_uptime();
}

static void pace_tick(void)
{
    double t;
    if (!pace_left) return;
    t = aa_uptime();
    if (t < pace_next) return;
    send_key(pace_key); pace_left--; pace_next = t + 0.06;
}
static void swipe(const char *c)
{
    char axis = 0; int dir = 0, clicks = 0, steps, key;
    if (sscanf(c, "swipe %c %d %d", &axis, &dir, &clicks) != 3 || clicks < 1) { aa_log("swipe: bad line '%s'", c); return; }
    steps = (clicks + aa_swipe_clicks - 1) / aa_swipe_clicks; if (steps > 4) steps = 4;
    key = axis == 'y' ? (dir == 0 ? KEY_DOWN : KEY_UP) : (dir == 0 ? KEY_RIGHT : KEY_LEFT);
    if (pace_left && pace_key == key) pace_left += steps; else pace_left = steps;       /* the same way again: more steps; another way: anew */
    if (pace_left > 6) pace_left = 6;
    pace_key = key;
    if (!pace_next || aa_uptime() >= pace_next) pace_tick();                              /* the first step at once */
    key_sent(axis == 'y' ? (dir == 0 ? "swipe down" : "swipe up") : (dir == 0 ? "swipe right" : "swipe left"));
    aa_log("swipe %c %s, %d clicks -> %d steps", axis, axis == 'y' ? (dir == 0 ? "down" : "up") : (dir == 0 ? "right" : "left"), clicks, steps);
}


/* returns 1 when the user asked to quit */
static int command(const char *c)
{
    static const struct { const char *name; int key; } k[] = {
        {"up", KEY_UP}, {"down", KEY_DOWN}, {"ok", KEY_CENTER}, {"back", KEY_BACK}, {"home", KEY_HOME},
        {"play", KEY_PLAYPAUSE}, {"next", KEY_NEXT}, {"prev", KEY_PREV}, {"search", KEY_SEARCH},
        {"dleft", KEY_LEFT}, {"dright", KEY_RIGHT}, {"media", KEY_MEDIA}, {"navigation", KEY_NAVIGATION}, {"tel", KEY_TEL}};
    unsigned i;
    if (!*c) return 0;
    if (!strcmp(c, "quit")) {
        pb_t p; pb_init(&p); pb_u(&p, 1, 1);
        send_pb(CH_CONTROL, M_SHUTDOWN_REQ, &p);
        aa_log("tx SHUTDOWN_REQUEST (quit)");
        return 1;
    }
    if (!strcmp(c, "refresh")) { if (aa_hidden) return 0; focus(2); focus(1); aa_log("video refresh: focus native -> projected"); return 0; }
    if (!strcmp(c, "pause")) { focus(2); aa_log("pictures paused"); return 0; }
    if (!strcmp(c, "left") || !strcmp(c, "right")) { send_rotary(!strcmp(c, "left") ? -1 : 1); aa_log("input %s", c); key_sent(c); return 0; }
    if (!strncmp(c, "padmove ", 8)) { touchpad_move(c); return 0; }
    if (!strncmp(c, "hold ", 5)) { hold(c); return 0; }
    if (!strncmp(c, "swipe ", 6)) { swipe(c); return 0; }
    if (!strncmp(c, "pad ", 4)) { touchpad(c); return 0; }
    for (i = 0; i < sizeof k / sizeof k[0]; ++i)
        if (!strcmp(c, k[i].name)) { send_key(k[i].key); aa_log("input %s", c); key_sent(c); return 0; }
    aa_log("unknown command '%s'", c);
    return 0;
}

static void av(const aa_msg_t *m)
{
    pb_t r; uint64_t v;
    pb_init(&r);
    switch (m->id) {
    case AV_SETUP_REQ:      /* sound: the phone may send 8 pieces ahead. With 1 it waited for our answer after each, and a prompt had holes (2026-12-23) */
        pb_u(&r, 1, 2); pb_u(&r, 2, m->ch == CH_CLUSTER && aa_cluster_interval > 0 ? 1 : m->ch != CH_VIDEO ? 8 : O->unacked > 0 ? (unsigned)O->unacked : 1); pb_u(&r, 3, 0);
        send_pb(m->ch, AV_SETUP_RESP, &r);
        aa_log("ch %d setup answered", m->ch);
        if (m->ch == CH_VIDEO) { focus(aa_hidden ? 2 : 1); aa_log("video focus: %s", aa_hidden ? "hidden, no pictures" : "projected"); }
        if (m->ch == CH_CLUSTER) { pb_t p; pb_init(&p); pb_u(&p, 1, 1); pb_u(&p, 2, 0); send_pb(CH_CLUSTER, AV_FOCUS_IND, &p); aa_log("cluster: video focus given"); }
        break;
    case AV_START:
        sess_id[m->ch] = pb_get_u(m->body, m->n, 1, &v) ? (unsigned)v : 0;
        aa_log("ch %d start, session %u", m->ch, sess_id[m->ch]);
        if (m->ch != CH_VIDEO && m->ch != CH_CLUSTER && S->audio_state) S->audio_state(m->ch, 1);
        break;
    case AV_STOP:
        aa_log("ch %d stop", m->ch);
        if (m->ch != CH_VIDEO && m->ch != CH_CLUSTER && S->audio_state) S->audio_state(m->ch, 0);
        break;
    case AV_FOCUS_REQ:
        v = 1; pb_get_u(m->body, m->n, 2, &v);
        if (m->ch == CH_CLUSTER) {               /* the cluster's map: always projected (it has no screen of Audi's to give back) */
            pb_t p; pb_init(&p); pb_u(&p, 1, 1); pb_u(&p, 2, 0); send_pb(CH_CLUSTER, AV_FOCUS_IND, &p);
            aa_log("cluster: video focus request mode %u, answered projected", (unsigned)v); break;
        }
        focus(v == 2 || aa_hidden ? 2 : 1);
        aa_log("video focus request mode %u", (unsigned)v);
        if (v == 2 && !aa_hidden && aa_exit) aa_exit();      /* the exit button in Android Auto: back to the car's menu */
        break;
    case AV_MEDIA: case AV_MEDIA_TS: {
        const unsigned char *d = m->body; size_t n = m->n;
        if (m->id == AV_MEDIA_TS) { if (n < 8) break; d += 8; n -= 8; }
        if (m->ch == CH_VIDEO) {
            ++vmsgs; vbytes += (unsigned long)n;
            if (vmsgs <= 3) aa_log("video msg %lu id=%d len=%u", vmsgs, m->id, (unsigned)n);
            if (vmsgs % 150 == 0) aa_log("video %lu msgs, %.1f MB, %.0f kbit/s avg", vmsgs, vbytes / 1e6,
                                          vbytes * 8 / 1000.0 / (aa_uptime() - t0 > 1 ? aa_uptime() - t0 : 1));
            key_picture(n);
            if (S->video) S->video(d, n);
        } else if (m->ch == CH_CLUSTER) {
            ++cl_frames; cl_bytes += (unsigned long)n;
            if (cl_frames == 1) cl_t0 = aa_uptime();
            if (cl_frames <= 3) aa_log("cluster: picture %lu, %u bytes", cl_frames, (unsigned)n);
            if (cl_frames % (aa_cluster_interval > 0 ? 40 : 300) == 0) aa_log("cluster: %lu pictures, %.1f KB, %.1f a second", cl_frames, cl_bytes / 1024.0,
                                             cl_frames / (aa_uptime() - cl_t0 > 1 ? aa_uptime() - cl_t0 : 1));
            if (cl_saved < aa_cluster_max) {                 /* the first 3 MB (laptop test: 100 MB), for a check on the laptop */
                FILE *f = fopen(aa_cluster_save, "ab");
                if (f) { fwrite(d, 1, n, f); fclose(f); cl_saved += (unsigned long)n; }
            }
        } else if (S->audio) S->audio(m->ch, d, n);
        if (m->ch == CH_CLUSTER && aa_cluster_interval > 0) { cl_ack_due = 1; cl_ack_sess = sess_id[m->ch]; break; }   /* confirmed later: fewer pictures */
        pb_u(&r, 1, sess_id[m->ch]); pb_u(&r, 2, 1);
        send_pb(m->ch, AV_ACK, &r);
        break; }
    default:
        break;
    }
}

/* first length-delimited field (string or message); 1 = found */
static int pb_get_b(const unsigned char *d, size_t n, int field, const unsigned char **o, size_t *on)
{
    size_t i = 0;
    while (i < n) {
        uint64_t key = 0, v = 0; int sh = 0;
        while (i < n) { key |= (uint64_t)(d[i] & 0x7f) << sh; sh += 7; if (!(d[i++] & 0x80)) break; }
        switch ((int)(key & 7)) {
        case 0: while (i < n && (d[i++] & 0x80)) ; break;
        case 2:
            sh = 0; while (i < n) { v |= (uint64_t)(d[i] & 0x7f) << sh; sh += 7; if (!(d[i++] & 0x80)) break; }
            if (v > n - i) return 0;
            if ((int)(key >> 3) == field) { *o = d + i; *on = (size_t)v; return 1; }
            i += (size_t)v; break;
        case 1: i += 8; break;
        case 5: i += 4; break;
        default: return 0;
        }
    }
    return 0;
}
/* road names for one text line: no line breaks or tabs, at most 120 bytes */
static void road_of(const unsigned char *s, size_t n, char *out, size_t on)
{
    size_t i, k = 0;
    for (i = 0; i < n && k + 1 < on && k < 120; ++i) out[k++] = s[i] < 32 ? ' ' : (char)s[i];
    out[k] = 0;
}
/* The legacy turn event (protocol 1.1): event + side -> the NavigationManeuver number of the newer messages */
static int maneuver_of(int ev, int side)
{
    int r = side == 2;
    switch (ev) {
    case 1: return 1; case 2: return 2;
    case 3: return r ? 6 : 5; case 4: return r ? 8 : 7; case 5: return r ? 10 : 9; case 6: return r ? 12 : 11;
    case 7: return r ? 16 : 15; case 8: return r ? 24 : 23; case 9: return r ? 26 : 25;
    case 10: return side == 1 ? 27 : r ? 28 : 29;
    case 11: return 30; case 12: return 31; case 13: return side == 1 ? 33 : 35; case 14: return 36;
    case 16: return 37; case 17: return 38; case 19: return side == 1 ? 41 : r ? 42 : 39;
    }
    return 0;
}
static char nav_last[200], road_last[140];   /* the phone repeats itself: only changes go on */
int aa_proto_minor = 6;                /* the version we ask for: 1.6; the file aa-proto with a number (1-7), or aa-proto-1.1 (main.c) */
int aa_nav_type = 1;                   /* the cluster service's type: 1 image, 2 enum (file aa-nav-type) - which one makes the phone send the current road */
static void nav_message(const aa_msg_t *m)
{
    char line[200], road[128] = "";
    uint64_t a = 0, b = 0, c = 0;
    const unsigned char *f, *g; size_t fn, gn;
    if (!S->nav) return;
    switch (m->id) {
    case 0x8003:                        /* status: 0 unavailable, 1 active, 2 inactive, 3 rerouting */
        pb_get_u(m->body, m->n, 1, &a); snprintf(line, sizeof line, "nav status %u", (unsigned)a); break;
    case 0x8004:                        /* next turn (1.1): road 1, side 2, event 3, (image 4), turn number 5, angle 6 */
        if (pb_get_b(m->body, m->n, 1, &f, &fn)) road_of(f, fn, road, sizeof road);
        b = 3; pb_get_u(m->body, m->n, 2, &b); pb_get_u(m->body, m->n, 3, &a);
        { uint64_t ex = 0, an = 0; pb_get_u(m->body, m->n, 5, &ex); pb_get_u(m->body, m->n, 6, &an);
          snprintf(line, sizeof line, "nav turn %d %u %u %s", maneuver_of((int)a, (int)b), (unsigned)ex, (unsigned)an, road); }
        break;
    case 0x8005:                        /* distance (1.1): metres 1, seconds 2 */
        pb_get_u(m->body, m->n, 1, &a); pb_get_u(m->body, m->n, 2, &b);
        snprintf(line, sizeof line, "nav dist %u %u", (unsigned)a, (unsigned)b); break;
    case 0x8006:                        /* state (1.6+): step 1 { maneuver 1 { type 1, exit 2, angle 3 }, road 2 { name 1 } } */
        {   static unsigned dumps, lastn;
            if (dumps < 12 && (dumps < 3 || m->n != lastn)) {
                char hx[3 * 96 + 1]; size_t i;
                for (i = 0; i < m->n && i < 96; i++) sprintf(hx + 3 * i, " %02x", m->body[i]);
                hx[3 * i] = 0; aa_log("nav state bytes (%u):%s", (unsigned)m->n, hx); dumps++; lastn = (unsigned)m->n; } }
        if (!pb_get_b(m->body, m->n, 1, &f, &fn)) return;
        if (pb_get_b(f, fn, 1, &g, &gn)) { pb_get_u(g, gn, 1, &a); pb_get_u(g, gn, 2, &b); pb_get_u(g, gn, 3, &c); }
        if (pb_get_b(f, fn, 2, &g, &gn) && pb_get_b(g, gn, 1, &g, &gn)) road_of(g, gn, road, sizeof road);
        snprintf(line, sizeof line, "nav turn %u %u %u %s", (unsigned)a, (unsigned)b, (unsigned)c, road); break;
    case 0x8007:                        /* position (1.6+): step distance 1 { distance 1 { metres 1 }, seconds 2 } */
        {   static unsigned dumps, lastn;   /* raw bytes, to find the current road: the first 6 and each new length, 30 at most */
            if (dumps < 30 && (dumps < 6 || m->n != lastn)) {
                char hx[3 * 96 + 1]; size_t i;
                for (i = 0; i < m->n && i < 96; i++) sprintf(hx + 3 * i, " %02x", m->body[i]);
                hx[3 * i] = 0; aa_log("nav position bytes (%u):%s", (unsigned)m->n, hx); dumps++; lastn = (unsigned)m->n; } }
        if (!pb_get_b(m->body, m->n, 1, &f, &fn)) return;
        if (pb_get_b(f, fn, 1, &g, &gn)) pb_get_u(g, gn, 1, &a);
        pb_get_u(f, fn, 2, &b);
        {   const unsigned char *h; size_t hn; char cur[128] = "", rl[140];      /* current road 3 { name 1 } */
            if (pb_get_b(m->body, m->n, 3, &g, &gn)) { if (pb_get_b(g, gn, 1, &h, &hn)) road_of(h, hn, cur, sizeof cur); }
            snprintf(rl, sizeof rl, "nav road %s", cur);
            if (cur[0] && strcmp(rl, road_last)) { snprintf(road_last, sizeof road_last, "%s", rl); aa_log("%s", rl); S->nav(rl); } }
        {   const unsigned char *h, *k; size_t hn, kn; uint64_t dm = 0, ds = 0; char dl[64];   /* destination 2 { distance 1 { metres 1 }, eta text 2, seconds 3 } */
            static char dest_last[64];
            if (pb_get_b(m->body, m->n, 2, &h, &hn)) {
                if (pb_get_b(h, hn, 1, &k, &kn)) pb_get_u(k, kn, 1, &dm);
                pb_get_u(h, hn, 3, &ds);
                snprintf(dl, sizeof dl, "nav dest %lu %lu", (unsigned long)dm, (unsigned long)ds);
                if (strcmp(dl, dest_last)) { snprintf(dest_last, sizeof dest_last, "%s", dl); S->nav(dl); } } }
        snprintf(line, sizeof line, "nav dist %u %u", (unsigned)a, (unsigned)b); break;
    default:
        aa_log("nav: message 0x%04x (%u bytes) not used", m->id, (unsigned)m->n); return;
    }
    if (!strcmp(line, nav_last)) return;
    snprintf(nav_last, sizeof nav_last, "%s", line);
    aa_log("%s", line);
    S->nav(line);
}

/* returns 0 to go on, 1 to end the session */
static int handle(const aa_msg_t *m)
{
    pb_t r; uint64_t v;
    pb_init(&r);
    if (!((m->id == AV_MEDIA || m->id == AV_MEDIA_TS) && ((m->ch >= CH_VIDEO && m->ch <= CH_SYSTEM) || m->ch == CH_CLUSTER)))
        aa_log("rx ch=%d fl=0x%02x msg=0x%04x len=%u", m->ch, m->flags, m->id, (unsigned)m->n);
    if ((m->flags & F_CONTROL) && m->id == M_CH_OPEN_REQ) {
        pb_u(&r, 1, 0);
        aa_send(m->ch, M_CH_OPEN_RESP, r.b, r.n, 1);
        aa_log("channel %d opened", m->ch);
        if (m->ch == CH_SENSOR) sensor_events();
        return 0;
    }
    if (m->ch == CH_CONTROL) {
        switch (m->id) {
        case M_SD_REQ: sd_response(); break;
        case M_PING_REQ:
            v = 0; pb_get_u(m->body, m->n, 1, &v); pb_u(&r, 1, v); send_pb(0, M_PING_RESP, &r); break;
        case M_AUDIO_FOCUS_REQ: {
            unsigned req, st;
            v = 1; pb_get_u(m->body, m->n, 1, &v); req = (unsigned)v;
            st = req == 4 ? 3 : req == 3 ? 7 : req;
            pb_u(&r, 1, st); send_pb(0, M_AUDIO_FOCUS_RESP, &r);
            aa_log("audio focus request %u -> state %u", req, st);
            break; }
        case M_NAV_FOCUS_REQ: pb_u(&r, 1, 2); send_pb(0, M_NAV_FOCUS_RESP, &r); break;
        case M_VOICE: v = 0; pb_get_u(m->body, m->n, 1, &v);
            aa_log("voice session %s", v == 1 ? "start (assistant)" : v == 2 ? "end" : "?"); break;
        case M_SHUTDOWN_REQ: aa_send(0, M_SHUTDOWN_RESP, 0, 0, 0); aa_log("phone requested shutdown"); ended = 1; return 1;
        case M_SHUTDOWN_RESP: aa_log("phone confirmed shutdown"); ended = 1; return 1;
        default: break;
        }
        return 0;
    }
    if (m->ch == CH_SENSOR && m->id == SENSOR_START_REQ) {
        v = 13; pb_get_u(m->body, m->n, 1, &v);
        pb_u(&r, 1, 0); send_pb(CH_SENSOR, SENSOR_START_RESP, &r);
        if (v == 10) { running = 1; night_event(); } else { drive_running = 1; sensor_events(); }
        return 0;
    }
    if (m->ch == CH_NAV && !(m->flags & F_CONTROL)) { nav_message(m); return 0; }
    if (m->ch == CH_CINPUT && m->id == INPUT_BINDING_REQ) {
        pb_u(&r, 1, 0); send_pb(CH_CINPUT, INPUT_BINDING_RESP, &r); aa_log("cluster: input binding accepted"); return 0;
    }
    if (m->ch == CH_INPUT && m->id == INPUT_BINDING_REQ) {
        pb_u(&r, 1, 0); send_pb(CH_INPUT, INPUT_BINDING_RESP, &r); aa_log("input binding accepted"); return 0;
    }
    if (m->ch == CH_MIC && m->id == MIC_REQ) {
        /* MicrophoneRequest {1 open, 4 max_unacked}; answer {1 session 0, 2 status 0 OK / 1 refused} */
        uint64_t open = 0, mx = 2;
        pb_get_u(m->body, m->n, 1, &open);
        pb_get_u(m->body, m->n, 4, &mx);
        mic_max_unacked = mx ? (int)mx : 1;
        if (open) {
            int ok = mic_on || (S->mic_open && S->mic_open() == 0);
            pb_u(&r, 1, 0); pb_u(&r, 2, ok ? 0 : 1); send_pb(CH_MIC, MIC_RESP, &r);
            if (ok && !mic_on) { mic_on = 1; mic_unacked = 0; mic_sent = 0; }
            aa_log(ok ? "microphone OPEN by the phone (assistant listening), max_unacked %d"
                      : "microphone request refused (no microphone helper)", mic_max_unacked);
        } else {
            if (mic_on && S->mic_close) S->mic_close();
            if (mic_on) aa_log("microphone closed by the phone: %lu chunks = %.1f s sent", mic_sent, mic_sent * 0.032);
            mic_on = 0;
            pb_u(&r, 1, 0); pb_u(&r, 2, 0); send_pb(CH_MIC, MIC_RESP, &r);
        }
        return 0;
    }
    if (m->ch == CH_MIC && m->id == AV_ACK) { if (mic_unacked > 0) --mic_unacked; return 0; }
    if ((m->ch >= CH_VIDEO && m->ch <= CH_SYSTEM) || m->ch == CH_CLUSTER) av(m);
    return 0;
}

/* A lost Wi-Fi phone does not close anything, and a still screen sends nothing either: ask every 1.5 s.
   Only a phone that has answered once is judged by its answers. 1 = gone */
#define PING_EVERY 1.5
#define PING_GONE 10.0      /* 6 s ended sessions while the MMI was busy for a few seconds (car, 2026-12-25) */
int aa_ping;
static double ping_at; static int ping_seen;
static int ping_check(double last)
{
    double now = aa_uptime();
    if (!aa_ping) return 0;
    if (now - ping_at >= PING_EVERY) {
        pb_t p; pb_init(&p); pb_u(&p, 1, aa_mono_us()); ping_at = now;
        if (send_pb(CH_CONTROL, M_PING_REQ, &p)) return 1;
    }
    if (!ping_seen || now - last < PING_GONE) return 0;
    aa_log("Wi-Fi: no answer from the phone for %.0f s", PING_GONE);
    return 1;
}

/* microphone audio to the phone: msg 0x0000 = 8-byte BE timestamp (us) + 1024 bytes PCM */
static void pump_mic(void)
{
    unsigned char b[8 + MIC_CHUNK];
    while (mic_on && S->mic_chunk && S->mic_chunk(b + 8)) {
        uint64_t ts = aa_mono_us();
        int i;
        if (mic_unacked >= mic_max_unacked + 4) continue;      /* phone behind: drop old audio */
        for (i = 0; i < 8; ++i) b[i] = (unsigned char)(ts >> (56 - 8 * i));
        aa_send(CH_MIC, AV_MEDIA_TS, b, sizeof b, 0);
        ++mic_unacked; ++mic_sent;
    }
}

int aa_session_run(const aa_opts_t *o, const aa_sinks_t *s, int (*poll_cmd)(char *buf, size_t n))
{
    unsigned char vb[4] = {0, 1, 0, 6};   /* 1.6: the phone also sends the road the car is on (0x8007 field 3), for Audi's cluster */
    aa_msg_t m;
    int r, quit = 0;
    double last;
    cl_ack_due = 0; cl_ack_last = 0;
    O = o; S = s; ended = 0; vmsgs = vbytes = 0; t0 = aa_uptime(); mic_on = 0; running = 0; drive_running = 0; nav_last[0] = 0; road_last[0] = 0; key_at = win_at = 0; win_max = 0; hold_key = hold_down = 0; pace_left = 0; pace_next = 0;
    memset(sess_id, 0, sizeof sess_id);
    /* 1. version */
    vb[3] = (unsigned char)aa_proto_minor;
    if (aa_send(CH_CONTROL, M_VER_REQ, vb, 4, 0)) { aa_log("send version failed"); return -1; }
    r = aa_recv(&m, 5000);
    if (r != 1 || m.id != M_VER_RESP || m.n < 6) { aa_log("no VERSION_RESPONSE (%d)", r); return -1; }
    aa_log("VERSION_RESPONSE %d.%d status=%d", (m.body[0] << 8) | m.body[1], (m.body[2] << 8) | m.body[3],
           (m.body[4] << 8) | m.body[5]);
    if ((m.body[4] << 8 | m.body[5]) != 0) return -1;
    /* 2. TLS */
    if (aa_tls_handshake(o->crt, o->key)) return -1;
    /* 3. AUTH_COMPLETE in clear, then everything encrypted */
    { pb_t p; pb_init(&p); pb_u(&p, 1, 0); send_pb(CH_CONTROL, M_AUTH, &p); }
    aa_tls_on();
    aa_log("tx AUTH_COMPLETE; session running");
    last = ping_at = aa_uptime(); ping_seen = 0;
    while (!ended) {
        char c[64];
        while (poll_cmd && poll_cmd(c, sizeof c)) { aa_path_stamp(c); if (command(c)) quit = 1; }
        hold_tick(); pace_tick(); cluster_tick();
        pump_mic();
        r = aa_recv(&m, 20);
        if (r == 1) last = aa_uptime();
        if (r == 1 && m.ch == CH_CONTROL && m.id == M_PING_RESP) { if (!ping_seen) aa_log("the phone answers our signs of life"); ping_seen = 1; r = 0; }
        if (r >= 0 && ping_check(last)) r = -1;
        if (r < 0) {
            if (mic_on && S->mic_close) S->mic_close();
            mic_on = 0; aa_log("connection closed (unplugged or phone ended it) after %lu video messages", vmsgs); return quit ? 1 : -2; }
        if (r == 1) { last = aa_uptime(); if (handle(&m)) break; }
        if (aa_uptime() - last > 60) { aa_log("60 s without data from the phone"); return -3; }
        if (o->seconds && aa_uptime() - t0 > o->seconds && !quit) {
            aa_log("time limit %d s reached", o->seconds);
            command("quit"); quit = 1;
            {   double end = aa_uptime() + 3;
                while (!ended && aa_uptime() < end && (r = aa_recv(&m, 100)) >= 0) if (r == 1) handle(&m); }
            break;
        }
    }
    if (mic_on && S->mic_close) S->mic_close();
    mic_on = 0;
    aa_log("session end: %lu video messages, %.1f MB%s", vmsgs, vbytes / 1e6, ended ? ", clean shutdown" : "");
    return quit ? 1 : 0;
}
