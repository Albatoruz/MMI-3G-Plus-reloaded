#include "cp_video_car.h"
#include "cp_h264.h"
#include "livefile.h"
#include "chipctl.h"
#include "aa.h"
#include "cpdsp.h"
#include <stdarg.h>
#include <stdio.h>
#include <time.h>

static struct cp_h264_kind kind;
static int told, in_chip, no_dec; static const char *dec;

uint64_t aa_mono_us(void)
{ struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + t.tv_nsec / 1000; }
double aa_uptime(void) { static uint64_t t0; if (!t0) t0 = aa_mono_us(); return (aa_mono_us() - t0) / 1e6; }
void aa_log(const char *f, ...)
{ va_list a; printf("[%7.2f] ", aa_mono_us() / 1e6); va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); }

int cp_vcar_start(const char *player, const char *blank, const char *film, const char *decoder, int fps)
{
    cp_h264_kind_init(&kind); told = in_chip = no_dec = 0; dec = decoder;
    if (cpd_car_file(dec)) return -1;
    if (livefile_start(film, 800, 480, fps, 4, aa_log) != 0) return -1;
    livefile_session();
    chip_setup(player, blank, film);
    chip_link(1);
    return 0;
}
void cp_vcar_show(int on) { chip_want(on); }
int cp_vcar_push(const unsigned char *b, int n)
{
    cp_h264_look(&kind, b, n);
    if (!told && kind.profile >= 0) { told = 1; aa_log("video: profile %d, level %d, CABAC %d", kind.profile, kind.level, kind.cabac); }
    livefile_push(b, n);
    return no_dec ? -1 : 0;
}
int cp_vcar_tick(void)
{
    int ev;
    /* each player start prepares the chip afresh; then ours goes in (again), and only then the film may open */
    if (!chip_prepared()) in_chip = 0;
    else if (!in_chip && !no_dec) { if (cpd_car_load(dec)) { no_dec = 1; chip_want(0); chip_link(0); aa_log("video: our decoder did not go into the chip, no picture"); } else in_chip = 1; }
    chip_ready(in_chip && livefile_ready());
    ev = chip_tick();
    return ev | (no_dec ? CHIP_DEAD : 0);
}
int cp_vcar_want_key(void) { return livefile_want_key(); }
void cp_vcar_stop(void) { chip_want(0); chip_link(0); chip_finish(12); livefile_stop(); if (dec) cpd_car_off(); }
