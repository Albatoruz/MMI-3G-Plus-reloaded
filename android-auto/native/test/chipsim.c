/* PC: chipplay.c itself with pretend hardware and time that runs as fast as the PC can: chipsim [SEED] */
#include <errno.h>
#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifndef SIGHUP
#define SIGHUP 1
#define SIGPIPE 13
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 0
#endif
#define F_SETFL 1
#define F_GETFL 2
static long T;      /* ms */
static int fail; static void ck(const char *w, int ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", w); fail += !ok; }
/* the world */
static int layer = 16, vp1, src1 = -1, width = 720, dsp, iomw, cam_real, films, opened, playing, rect, stuck, unus, renews, violations, never, eof_now, lost_ok;
static long cam_since, film_born, want_since = -1; static int wanted, beat = 1, audi_film; static char out[200000]; static int on;
static char cmds[4096]; static int cn;
static struct { char l[64]; } lines[64]; static int ln;
static void logl(const char *s) { if (ln < 64) strcpy(lines[ln++].l, s); }
static void put(const char *s) { cn += sprintf(cmds + cn, "%s\n", s); }
static void (*script)(void); static long step_at;
static void camera_real(int up)
{
    if (up == cam_real) return;
    cam_real = up; cam_since = T;
    if (up) { logl("dev-videoctrl: VP0: source changed to 1"); src1 = 0; vp1 = 1; layer = 17; logl("dev-videoctrl: VP1: vcap enabled"); }
    else { vp1 = 0; layer = 16; logl("dev-videoctrl: VP1: vcap disabled"); }
}
static void world(int ms)
{
    while (ms > 0) {
        int d = ms > 10 ? 10 : ms; ms -= d; T += d;
        if (beat && T % 1000 < d) put("t");
        if (script) script();
        if (cam_real && T - cam_since > 400 && (width != 720 || src1 != 0 || !vp1 || layer != 17)) violations++;
        if (!cam_real && !audi_film && layer == 17) violations++;
    }
}
static void sim_sleep(unsigned us) { world(us / 1000 ? us / 1000 : 1); }
static int sim_clock(int c, struct timespec *t) { t->tv_sec = T / 1000; t->tv_nsec = T % 1000 * 1000000; return 0; }
static int sim_read(int fd, void *b, int n) { int k = cn < n ? cn : n; if (!k) { if (eof_now) return 0; errno = EAGAIN; return -1; } memcpy(b, cmds, k); memmove(cmds, cmds + k, cn - k); cn -= k; return k; }
static int sim_printf(const char *f, ...) { va_list a; int n; if (on > (int)sizeof out - 400) on = 0; va_start(a, f); n = vsnprintf(out + on, 300, f, a); va_end(a); on += n; return n; }
static int sim_fcntl(int a, int b, ...) { return 0; }
static int sim_access(const char *a, int b) { return 0; }
#include "../iomplay.h"
#include "../lmshow.h"
#include "../vchip.h"
#include "../camwatch.h"
int iom_open(const char *n) { opened++; return 5; }
int iom_input(int fd, const char *p, long long id) { if (strstr(p, "LIVE")) { films++; film_born = T; rect = 0; } return 0; }
int iom_play(int fd) { playing = 1; return 0; }
int iom_stop(int fd) { playing = 0; return 0; }
int iom_input_off(int fd) { return 0; }
int iom_rect(int fd, const int *s, const int *d) { rect = d != 0; return 0; }
int iom_time(int fd, unsigned t[8]) { int i; for (i = 0; i < 8; i++) t[i] = stuck ? 7 : T; return 0; }
int iom_error(int fd, unsigned e[4]) { return 0; }
static int sim_close(int fd) { opened--; return 0; }
static int front;                                         /* Audi's layer stands in front of ours / of the camera */
int lm_show(const int *l, int n) { front = n == 2 && l[0] == 16; layer = n == 2 ? l[1] : l[0]; world(20); return 0; }
int video_input(int v) { vp1 = v; if (v) src1 = 1; logl(v ? "dev-videoctrl: VP1: vcap enabled" : "dev-videoctrl: VP1: vcap disabled"); world(20); return 0; }
int video_camera(void) { src1 = 0; vp1 = 1; logl("dev-videoctrl: VP1: vcap enabled"); return 0; }
int video_mode(int m) { world(10); return 0; }
int vc_open(void) { return 0; }
int vc_check(void) { return unus; }
int vc_width_check(int v) { iomw = v; return 0; }
int vc_dsp_on(int v) { dsp = v; return 0; }
int vc_capture(int v) { width = v ? 800 : 720; return 0; }
int vc_all_off(void) { dsp = iomw = 0; width = 720; return 0; }
int vc_idle(void) { return 50; }
int cam_open(void) { return 0; }
int cam_poll(cam_t *c, long now, int v) { int i; for (i = 0; i < ln; i++) { int was = c->up; cam_line(c, lines[i].l, now); (void)was; } ln = 0; return 0; }
static int sim_close_real(int fd) { return sim_close(fd); }
#define usleep sim_sleep
#define clock_gettime sim_clock
#define read sim_read
#define printf sim_printf
#define fcntl sim_fcntl
#define access sim_access
#define close sim_close_real
static int film20;                                        /* 1 = the older film of 20 minutes */
#include <sys/stat.h>
static int sim_stat(const char *p, struct stat *s) { s->st_size = film20 ? 1966080000L : 51000000L; return 0; }
#define stat(p, s) sim_stat(p, s)
#define main chip_main
#include "../chipplay.c"
#undef printf
#undef main
static int S, before; static long t_shown;
static int run(void (*s)(void))
{
    char *v[] = { "aa-chip", "run", "blank.mp4", "/fs/aa/LIVE.mp4" };
    T = 100000; layer = 16; vp1 = 0; src1 = -1; width = 720; dsp = iomw = cam_real = films = opened = playing = rect = stuck = violations = eof_now = audi_film = on = cn = ln = 0; beat = 1; S = 0; step_at = T; script = s; if (before) camera_real(1);
    quit = 0; fd = -1; want = ready = shown = vin = bad = 0; memset(&cam, 0, sizeof cam);
    return chip_main(4, v);
}

static int back(void) { return !dsp && !iomw && width == 720 && opened == 0 && !playing; }
#define AT(n, ms) if (S == n && T - step_at >= (ms) && (S++, step_at = T, 1))
static int r1, r2, r3, r4, r5;
static void normal(void)
{
    AT(0, 200) { put("show"); put("play"); }
    AT(1, 8000) { r1 = layer == 37 && width == 800 && src1 == 1 && vp1 && rect && dsp; put("hide"); }
    AT(2, 200) { r2 = layer == 16 && width == 720 && !vp1; put("show"); }
    AT(3, 250) { r3 = layer == 37 && films == 1; layer = 16; put("again"); }
    AT(4, 100) { r4 = layer == 37; rect = 0; }
    AT(5, 1200) { r5 = rect; }
    AT(6, 5L * 3600 * 1000) { r5 += films == (film20 ? 26 : 1) && layer == 37; eof_now = 1; }
}
/* Audi's small windows over our picture */
static void windows(void)
{
    AT(0, 200) { put("show"); put("play"); }
    AT(1, 8000) { r1 = layer == 37 && !front; put("window 1"); }
    AT(2, 120) { r1 += layer == 37 && front; layer = 16; front = 0; put("again"); }
    AT(3, 120) { r2 = layer == 37 && front; put("window 0"); }
    AT(4, 120) { r2 += layer == 37 && !front; put("window 1"); }
    AT(5, 120) { put("hide"); }
    AT(6, 200) { r3 = layer == 16; put("show"); }
    AT(7, 300) { r3 += layer == 37 && !front; put("window 1"); }
    AT(8, 200) { camera_real(1); }
    AT(9, 3000) { r4 = layer == 17; put("window 0"); }
    AT(10, 300) { r4 += layer == 17; put("window 1"); }
    AT(11, 300) { r4 += layer == 17; camera_real(0); }
    AT(12, 2500) { r5 = layer == 37 && front; put("window 0"); }
    AT(13, 200) { r5 += layer == 37 && !front; put("window 1"); }
    AT(14, 200) { eof_now = 1; }
}
static void cams(void)
{
    AT(0, 100) { put("show"); put("play"); }
    AT(1, 9000) camera_real(1);
    AT(2, 3000) { r1 = layer == 17 && width == 720; camera_real(0); }
    AT(3, 700) { r2 = layer == 37 && width == 800; layer = 16; }
    AT(4, 2000) { r3 = layer == 37; camera_real(1); }
    AT(5, 1000) { put("hide"); }
    AT(6, 1000) { r4 = layer == 17; camera_real(0); }
    AT(7, 3000) { r4 += layer == 16 && !strstr(out, "Audi plays"); camera_real(1); }
    AT(8, 3000) { eof_now = 1; }
}

static void camfirst(void) { AT(0, 0) { if (!before) camera_real(1); put("show"); put("play"); } AT(1, 9000) { r1 = films == 0 && (before ? !dsp && !opened : 1) && layer == 17 && width == 720; camera_real(0); } AT(2, 9000) { r2 = layer == 37; eof_now = 1; } }
static void s_film(void) { AT(0, 100) { put("show"); put("play"); } AT(1, 9000) put("hide"); AT(2, 5000) { audi_film = 1; layer = 37; vp1 = src1 = 1; logl("dev-videoctrl: VP1: vcap enabled"); } }
static void hold(void) { AT(0, 100) { put("show"); put("play"); } AT(1, 9000) { put("hide"); t_shown = T; } }
static void nobeat(void) { AT(0, 100) { put("show"); put("play"); } AT(1, 9000) { beat = 0; } AT(2, 6500) { r1 = layer == 16; beat = 1; } AT(3, 500) { eof_now = 1; } }
static void still_(void) { AT(0, 100) { put("show"); put("play"); } AT(1, 9000) stuck = 1; }
static void early(void) { AT(0, 1500) eof_now = 1; }
static void rnd(void)
{
    static long nx; if (T < nx && nx - T < 5000) return; nx = T + rand() % 3000;
    switch (rand() % 8) { case 0: case 1: camera_real(!cam_real); break; case 2: if (!cam_real) { put("show"); } else put("show"); break; case 3: put("hide"); break; case 4: put("again"); break; case 5: put("play"); break; case 6: put("show"); break; }
    if (T > 100000 + 3600L * 1000 * 20) eof_now = 1;
}
int main(int c, char **v)
{
    int e; long t; srand(c > 1 ? atoi(v[1]) : 3);
    e = run(normal); ck("shown with every setting", r1); ck("hide: menu, input off, width back", r2); ck("shown again within 0.25 s, same film", r3); ck("again", r4); ck("place sent again; 5 hours without a new start, still shown", r5 == 2); ck("end: everything back", !e && back() && layer == 16 && !vp1);
    film20 = 1; r5 = 0; e = run(normal); ck("older film: 5 hours: 26 films, still shown", r5 == 2 && !e); film20 = 0;
    e = run(windows); ck("Audi's window: its layer in front, ours stays", r1 == 2); ck("  also after a screen change of Audi; gone again", r2 == 2); ck("  closed with a window: menu; opened again without it", r3 == 2);
    ck("  camera meanwhile: the camera's layers stay", r4 == 3 && violations == 0); ck("  after the camera: window in front again", r5 == 2); ck("  ended with a window: everything back", !e && back() && layer == 16);
    e = run(cams); ck("camera on: its own width and layer", r1); ck("back within 0.7 s", r2); ck("Audi's late menu is covered", r3); ck("closed during the camera: camera stays, then menu, no false film", r4 == 2); ck("ended with the camera on: camera has everything", cam_real && layer == 17 && width == 720 && vp1 && src1 == 0 && violations == 0 && back());
    e = run(camfirst); ck("camera comes while preparing: it stays", r1); ck("  then it starts", r2 && violations == 0 && back());
    before = 1; e = run(camfirst); before = 0; ck("camera on before the start: nothing is touched", r1); ck("  then it starts", r2 && violations == 0 && back());
    e = run(s_film); ck("Audi's film after closing: we leave, its picture stays", layer == 37 && vp1 && back() && strstr(out, "Audi plays"));
    e = run(hold); t = T - t_shown; ck("closed for 5 minutes: chip given back", back() && t > 295000 && t < 315000);
    e = run(nobeat); ck("no sign of life for 6 s: Audi's menu", r1 && strstr(out, "@lost") && back());
    e = run(still_); ck("picture stands still: tried again 3 times, then ended", e == 1 && films == 4 && back() && layer == 16);
    e = run(early); ck("ended while preparing: nothing changed", back() && films == 0);
    unus = 1; e = run(early); ck("not usable: says so, nothing changed", e && strstr(out, "@unusable") && back()); unus = 0;
    e = run(rnd); ck("20 hours of random buttons and camera: camera never disturbed", violations == 0); ck("  everything back", back());
    if (violations) printf("violations %d\n", violations);
    printf("RESULT %s\n", fail ? "FAILED" : "all ok"); return fail;
}
