/* See chipctl.h. Tested on the PC with a player played by a script (test/fakechip.py). */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aa.h"
#include "proc.h"
#include "chipctl.h"
#ifdef _WIN32
#include <windows.h>
#define NAP(x) Sleep(x)
#else
#include <unistd.h>
#define NAP(x) usleep((x) * 1000)
#endif
#define PREP_S 40.0       /* checks, short film, values */
static double silent_s(void) { static double s; const char *e; if (!s) { e = getenv("AA_CHIP_SILENT"); s = e && atof(e) > 0 ? atof(e) : 20.0; } return s; }     /* tests: AA_CHIP_SILENT */
#define SILENT_S (silent_s()) /* a busy MMI (100 % for seconds) can keep the player from answering: 11 s seen on a second car */
#define HIDE_S 2.0
enum { OFF, RUN, ENDING, CLEAN, DEAD, STALLED };   /* STALLED: it stopped answering, we wait for it to end, then it may take over again */
static const char *prog, *blank, *film;
static int st = DEAD, linked, want, ready, shown, prepared, unusable, ended, fails, told_show, told_ready, reported_dead;
static int over, told_over;
static double born, last_t, last_out, hide_at, next_start, shown_at;
static proc_t *p; static pthread_t th; static int have_th;
static proc_t *old_p; static pthread_t old_th; static int stalls; static double stalled_at;
/* the reader thread only fills these */
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static char q[32][16]; static int qn, at_end;

static void *reader(void *a)
{
    proc_t *r = (proc_t *)a; static char b[512]; int n = 0, k; char *e;
    while ((k = proc_read(r, b + n, sizeof b - 1 - (size_t)n)) > 0) {
        n += k; b[n] = 0;
        while ((e = strchr(b, '\n')) != 0) {
            *e = 0; if (e > b && e[-1] == '\r') e[-1] = 0;
            if (b[0] == '@') { pthread_mutex_lock(&mx); if (qn < 32) { snprintf(q[qn], sizeof q[0], "%.15s", b); qn++; } pthread_mutex_unlock(&mx); }
            if (strcmp(b, "@t")) aa_log("chip: %s", b);
            n -= (int)(e + 1 - b); memmove(b, e + 1, (size_t)n + 1);
        }
        if (n >= (int)sizeof b - 1) n = 0;
    }
    pthread_mutex_lock(&mx); at_end = 1; pthread_mutex_unlock(&mx);
    return 0;
}
static int launch(const char *what)
{
    const char *v[6]; int n = 0; double t = aa_uptime();
    v[n++] = prog; v[n++] = what; if (!strcmp(what, "run")) { v[n++] = blank; v[n++] = film; } v[n] = 0;
    qn = at_end = 0; shown = prepared = ended = told_show = told_ready = told_over = 0; hide_at = 0;
    born = last_t = last_out = t; have_th = 0;
    if (!(p = proc_start_args(v))) { aa_log("chip: %s not started", prog); return -1; }
    if (pthread_create(&th, 0, reader, p)) { proc_stop(p, 1); p = 0; return -1; }
    have_th = 1;
    return 0;
}
static void reap(void) { if (have_th) pthread_join(th, 0); have_th = 0; if (p) proc_stop(p, 0); p = 0; }
static void order(const char *s) { char b[24]; int n = snprintf(b, sizeof b, "%s\n", s); if (p) proc_write(p, b, (size_t)n); }

void chip_setup(const char *a, const char *b, const char *c) { prog = a; blank = b; film = c; st = OFF; }
void chip_link(int on) { linked = on; if (!on) ready = 0; }
void chip_want(int on) { want = on; }
void chip_ready(int on) { ready = on; }
void chip_window(int on) { over = on; }
void chip_again(void) { if (st == RUN && shown) order("again"); }
int chip_shown(void) { return shown; }
int chip_quick(void) { return st == RUN && prepared && ready; }
int chip_prepared(void) { return st == RUN && prepared; }       /* CarPlay project change */
int chip_dead(void) { return st == DEAD; }
int chip_stalled(void) { return st == STALLED; }
int chip_ending(void) { return st == ENDING || st == CLEAN; }

static void failed(const char *why)
{
    fails++; next_start = aa_uptime() + 2;
    aa_log("chip: failure %d: %s", fails, why);
    if (fails >= 3 || unusable) st = DEAD;
}
int chip_tick(void)
{
    char l[32][16]; int i, n, end, ev = 0; double t = aa_uptime();
    if (st == DEAD) { if (reported_dead) return 0; reported_dead = 1; return CHIP_DEAD; }
    if (st == STALLED) {                            /* our own decoder shows the picture meanwhile */
        pthread_mutex_lock(&mx); end = at_end; pthread_mutex_unlock(&mx);
        if (end) {
            pthread_join(old_th, 0); proc_stop(old_p, 0); old_p = 0;
            st = OFF; next_start = t + 3; fails = 0;
            aa_log("chip: the stuck player has ended: the video chip may take over again");
            return CHIP_BACK;
        }
        if (t - stalled_at > 120) { st = DEAD; reported_dead = 1; aa_log("chip: the stuck player does not end: our own decoder until the next start"); }
        return 0;
    }
    if (st == OFF) {
        if (linked && want && t >= next_start) { if (launch("run")) failed("no process"); else st = RUN; }
        return st == DEAD ? (reported_dead = 1, CHIP_DEAD) : 0;
    }
    pthread_mutex_lock(&mx); n = qn; memcpy(l, q, sizeof l); qn = 0; end = at_end; pthread_mutex_unlock(&mx);
    for (i = 0; i < n; i++) {
        last_out = t;
        if (!strcmp(l[i], "@ready")) prepared = 1;
        else if (!strcmp(l[i], "@shown")) { shown = 1; shown_at = t; if (want) ev |= CHIP_SHOWN; }
        else if (!strcmp(l[i], "@hidden")) { shown = 0; hide_at = 0; ev |= CHIP_HIDDEN; }
        else if (!strcmp(l[i], "@lost")) { shown = 0; ev |= CHIP_LOST; }
        else if (!strcmp(l[i], "@unusable")) unusable = 1;
        else if (!strcmp(l[i], "@gone")) { unusable = 1; ev |= CHIP_GONE; }      /* CarPlay project change */
        else if (!strcmp(l[i], "@end")) ended = 1;
    }
    if (end) {
        int was = shown, clean = st == CLEAN, early = st == RUN && want && linked && prepared;
        reap(); shown = prepared = 0;
        if (unusable) { st = OFF; failed("not usable on this MMI"); }
        else if (clean) { st = OFF; if (fails >= 3) st = DEAD; }
        else if (!ended) {                          /* crashed: put the values back with a fresh process */
            failed("ended unexpectedly");
            if (!launch("off")) st = CLEAN;
        } else if (st == RUN && want && linked) { st = OFF; failed(early ? "ended while open" : "ended while preparing"); }
        else { st = OFF; next_start = 0; }
        if (was) ev |= CHIP_LOST;
        if (st == DEAD) { reported_dead = 1; ev |= CHIP_DEAD; }
        return ev;
    }
    if (st == RUN) {
        if (fails && shown && t - shown_at > 60) fails = 0;
        if (!linked) { proc_eof(p); st = ENDING; last_out = t; return ev; }
        if (ready && !told_ready) { told_ready = 1; order("play"); }
        if (over != told_over) { told_over = over; order(over ? "window 1" : "window 0"); }
        if (want != told_show) { told_show = want; order(want ? "show" : "hide"); hide_at = want || !shown ? 0 : t; }
        if (t - last_t >= 1.0) { last_t = t; order("t"); }
        if (hide_at && t - hide_at > HIDE_S) { hide_at = 0; ev |= CHIP_LOST; aa_log("chip: did not hide in time"); }
    }
    if (t - last_out > (st == RUN && prepared ? SILENT_S : PREP_S)) {
        aa_log("chip: no answer for %.0f s", t - last_out);
        /* it may hang inside a driver, where nothing can end it: leave it alone, never wait for it */
        proc_leave(p); shown = prepared = 0;
        if (have_th && stalls < 2) { old_p = p; old_th = th; st = STALLED; stalled_at = t; stalls++; aa_log("chip: waiting for it to end (%d)", stalls); }
        else { st = DEAD; reported_dead = 1; }
        p = 0; have_th = 0;
        ev |= CHIP_LOST | CHIP_DEAD;
    }
    return ev;
}
void chip_finish(double max_s)
{
    double end = aa_uptime() + max_s;
    linked = want = 0;
    while (st != DEAD && st != OFF && aa_uptime() < end) { chip_tick(); NAP(50); }
    if (st != OFF && st != DEAD) aa_log("chip: still busy at the end");
}
