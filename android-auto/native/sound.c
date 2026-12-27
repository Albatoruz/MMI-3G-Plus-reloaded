/* see sound.h. One thread feeds the player; the session only fills the ring. */
#include <pthread.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define NAP(ms) Sleep(ms)
#else
#include <unistd.h>
#define NAP(ms) usleep((ms) * 1000)
#endif
#include "aa.h"
#include "proc.h"
#include "sound.h"
#define RING (12 * 32000)               /* 12 s: the wait for the connection, and a prompt sent faster than it is spoken */
#define ASK_S 4.0                       /* no connection for this long: this piece stays silent */
#define LINGER_S 1.8                    /* after the voice was heard: the next part of one announcement follows within about 1.5 s
                                         * (Waze, car 2026-12-25: the music came up in between): keep the connection, the music stays down */
#define TAIL_S 0.55                     /* the player's reserve (0.35 s) and the car's output (0.19 s): heard this much after it got the sound */
#define HANG_S 6.0                      /* the player takes nothing for this long: it hangs */
static const char *const *prog;
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static unsigned char ring[RING]; static size_t rd, fill, lost;
static int holding;                     /* our player has the output. Only then we ask: with the connection up, one of Audi's programs takes it (2026-12-23) */
static int want, granted, talking, refused, running, abortp;     /* want: we need the connection */
static double asked, quiet, busy_since; static proc_t *pl;
static unsigned long played; static int next; static double play0;       /* play0: when this piece's first sound went to the player */

void snd_setup(const char *const *player) { prog = player; }

static void watch(void)                 /* mx is held. The music is down while we have the connection: never keep it for a player that hangs */
{
    if (busy_since && pl && !abortp && aa_uptime() - busy_since > HANG_S) { aa_log("sound: player hangs, ended"); abortp = refused = 1; want = 0; proc_leave(pl); }
}
int snd_wanted(void) { int w; pthread_mutex_lock(&mx); watch(); w = want && holding; pthread_mutex_unlock(&mx); return w; }

static void drop(void) { rd = fill = 0; }
static int piece(void)                  /* one connection: ask, play, give back. 1 = the next one is waiting already */
{
    static unsigned char b[1280]; proc_t *p = 0; int started = 0, dead = 0, again;
    if (next) { pthread_mutex_lock(&mx); next = 0; want = 1; granted = 0; asked = quiet = aa_uptime(); pthread_mutex_unlock(&mx); }
    started = 1; p = proc_start_args(prog);
    if (!p) { aa_log("sound: player not started"); dead = 1; }
    else {
        char c[160]; int r, ok = 0;
        pthread_mutex_lock(&mx); pl = p; busy_since = aa_uptime(); pthread_mutex_unlock(&mx);
        while (!ok && (r = proc_read(p, c, sizeof c - 1)) > 0) {
            c[r] = 0; ok = strstr(c, "ready") != 0;
            while (r && c[r - 1] < 32) c[--r] = 0;
            if (strcmp(c, "ready")) aa_log("sound: %s", c);
        }
        pthread_mutex_lock(&mx); busy_since = 0; asked = quiet = aa_uptime(); holding = ok; pthread_mutex_unlock(&mx);
        if (!ok) dead = 1;
    }
    for (;;) {
        size_t n = 0; double t = aa_uptime(); int stop = 0;
        pthread_mutex_lock(&mx);
        if (!want || abortp) stop = 2;
        else if (!granted) {
            if (t - asked > ASK_S) { aa_log("sound: no connection from the car's sound system, this one stays silent"); refused = 1; stop = 2; }
        } else if (fill) {
            size_t k = fill < sizeof b ? fill : sizeof b, a = RING - rd < k ? RING - rd : k;
            memcpy(b, ring + rd, a); memcpy(b + a, ring, k - a); rd = (rd + k) % RING; fill -= k; n = k; quiet = t;
        } else if (!talking && t - (play0 && play0 + played / 32000.0 + TAIL_S > quiet ? play0 + played / 32000.0 + TAIL_S : quiet) > LINGER_S) stop = 1;
        else if (t - quiet > 15) stop = 1;               /* "start" without sound or without an end */
        if (stop == 2 || dead) { drop(); }
        if (stop || dead) { if (dead) refused = 1; pthread_mutex_unlock(&mx); break; }
        pthread_mutex_unlock(&mx);
        if (n) {
            int e; if (!play0) play0 = aa_uptime(); busy_since = aa_uptime(); e = proc_write(p, b, n); busy_since = 0;
            if (e) { aa_log("sound: player gone"); dead = 1; } else played += n;
        } else NAP(15);
    }
    if (p) {
        char c[160]; int r; proc_eof(p);
        if (abortp || dead || refused) proc_leave(p);
        busy_since = aa_uptime();
        while ((r = proc_read(p, c, sizeof c - 1)) > 0) { c[r] = 0; while (r && c[r - 1] < 32) c[--r] = 0; if (r) aa_log("sound: %s", c); }
        busy_since = 0;
        pthread_mutex_lock(&mx); pl = 0; pthread_mutex_unlock(&mx);
        proc_stop(p, 0);
    }
    pthread_mutex_lock(&mx);
    if (started) aa_log("sound: %.1f s given to the car%s", played / 32000.0, lost ? ", some was lost" : "");
    want = granted = abortp = holding = 0; pl = 0; played = 0; play0 = 0; lost = 0; running = 0; busy_since = 0;
    if (!refused && fill) { running = 1; next = 1; }                      /* a new piece came in the last moment */
    again = running;
    pthread_mutex_unlock(&mx);
    return again;
}
static void *feeder(void *arg) { while (piece()) NAP(200); return arg; }     /* 0.2 s: so that the menu software sees the end of the last one */
static void begin(void)                 /* mx is held */
{
    pthread_t t; pthread_attr_t a;
    if (running || refused || !prog) return;
    running = want = 1; granted = 0; asked = quiet = aa_uptime();
    pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &a, feeder, 0)) { running = want = 0; aa_log("sound: no thread"); }
    pthread_attr_destroy(&a);
}
void snd_start(void)
{
    pthread_mutex_lock(&mx); talking = 1; refused = 0; pthread_mutex_unlock(&mx);
}
void snd_data(const unsigned char *d, size_t n)
{
    size_t w, a;
    if (!prog) return;
    pthread_mutex_lock(&mx);
    watch();
    if (!refused && !abortp) {
        begin();
        if (n > RING - fill) { lost += n; }
        else if (running) { w = (rd + fill) % RING; a = RING - w < n ? RING - w : n; memcpy(ring + w, d, a); memcpy(ring, d + a, n - a); fill += n; }
    }
    pthread_mutex_unlock(&mx);
}
void snd_stop(void) { pthread_mutex_lock(&mx); talking = 0; pthread_mutex_unlock(&mx); }
void snd_grant(int on)
{
    pthread_mutex_lock(&mx);
    if (want) {
        if (on) granted = 1;
        else { refused = 1; abortp = 1; want = 0; if (pl) proc_leave(pl); aa_log("sound: the car needs its sound system for something else"); }
    }
    pthread_mutex_unlock(&mx);
}
void snd_end(void)
{
    pthread_mutex_lock(&mx); talking = 0; drop(); if (want) { abortp = 1; want = 0; if (pl) proc_leave(pl); } pthread_mutex_unlock(&mx);
}
