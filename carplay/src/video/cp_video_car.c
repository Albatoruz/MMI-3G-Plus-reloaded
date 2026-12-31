#include "cp_video_car.h"
#include "cp_h264.h"
#include "livefile.h"
#include "chipctl.h"
#include "aa.h"
#include "cpdsp.h"
#include "../net/cp_thread.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#define FILM_FPS 30      /* NEVER 25: below 26 or so the chip uses its other output table, which stays at 720: strips instead of a picture (test12, and shown in our own car) */

static struct cp_h264_kind kind;
static int told, in_chip; static volatile int no_dec, want, run; static const char *dec;
/* The player needs a sign of life every few seconds, else it gives the screen back. The main thread can stand in a USB transfer for longer. */
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER; static pthread_t th; static int have_th, events; static double lost_at;
static int step(void);
static void *ticker(void *x)
{ (void)x; cp_thread("chip"); while (run) { int ev; pthread_mutex_lock(&mx); ev = step(); events |= ev; pthread_mutex_unlock(&mx); usleep(20000); } return 0; }

uint64_t aa_mono_us(void)
{ struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + t.tv_nsec / 1000; }
double aa_uptime(void) { static uint64_t t0; if (!t0) t0 = aa_mono_us(); return (aa_mono_us() - t0) / 1e6; }
void aa_log(const char *f, ...)
{ va_list a; printf("[%7.2f] ", aa_mono_us() / 1e6); va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); }

int cp_vcar_start(const char *player, const char *blank, const char *film, const char *decoder)
{
    pthread_attr_t pa; const char *l = getenv("CP_LEAD"); int lead = l ? atoi(l) : 0;      /* pictures ready before the chip needs them, 33 ms each: Android Auto felt best with 2 in our own car */
    if (lead < 1 || lead > 8) lead = 2;
    cp_h264_kind_init(&kind); told = in_chip = no_dec = want = events = 0; lost_at = 0; dec = decoder;
    if (cpd_car_file(dec)) return -1;
    if (livefile_start(film, 800, 480, FILM_FPS, lead, aa_log) != 0) return -1;
    livefile_session();
    chip_setup(player, blank, film);
    chip_link(1);
    run = 1; pthread_attr_init(&pa); pthread_attr_setstacksize(&pa, 65536); have_th = !pthread_create(&th, &pa, ticker, 0);
    return have_th ? 0 : -1;
}
void cp_vcar_show(int on) { if (!run) return; pthread_mutex_lock(&mx); want = on; lost_at = 0; chip_want(on); pthread_mutex_unlock(&mx); }
int cp_vcar_on_screen(void) { return run && want && chip_shown(); }
void cp_vcar_again(void) { pthread_mutex_lock(&mx); if (run && want) chip_again(); pthread_mutex_unlock(&mx); }
void cp_vcar_window(int on) { pthread_mutex_lock(&mx); if (run && want) chip_window(on); pthread_mutex_unlock(&mx); }
int cp_vcar_push(const unsigned char *b, int n)
{
    cp_h264_look(&kind, b, n);
    if (!told && kind.profile >= 0) { told = 1; aa_log("video: profile %d, level %d, CABAC %d", kind.profile, kind.level, kind.cabac); }
    livefile_push(b, n);
    return no_dec ? -1 : 0;
}
int cp_vcar_tick(void) { int ev; if (pthread_mutex_trylock(&mx)) return 0; ev = events; events = 0; pthread_mutex_unlock(&mx); return ev; }
int cp_vcar_status(struct cpd_stat *s) { int r; pthread_mutex_lock(&mx); r = cpd_car_status(s); pthread_mutex_unlock(&mx); return r; }
static int step(void)
{
    int ev;
    /* each player start prepares the chip afresh; then ours goes in (again), and only then the film may open */
    if (!chip_prepared()) in_chip = 0;
    else if (!in_chip && !no_dec) { if (cpd_car_load(dec)) { no_dec = 1; chip_want(0); chip_link(0); aa_log("video: our decoder did not go into the chip, no picture"); } else in_chip = 1; }
    chip_ready(in_chip && livefile_ready());
    ev = chip_tick();
    /* the player gave the screen back although the iPhone still sends: ask for it again */
    if (ev & CHIP_LOST && want && !(ev & CHIP_DEAD)) { aa_log("video: the picture was taken off the screen, showing it again"); chip_want(0); lost_at = aa_uptime(); }
    if (lost_at > 0 && aa_uptime() - lost_at > 2) { lost_at = 0; chip_want(want); }
    return ev | (no_dec ? CHIP_DEAD : 0);
}
int cp_vcar_want_key(void) { return livefile_want_key(); }
void cp_vcar_stop(void) { run = 0; if (have_th) pthread_join(th, 0); have_th = 0; want = 0; chip_want(0); chip_link(0); chip_finish(12); livefile_stop(); if (dec) cpd_car_off(); }
