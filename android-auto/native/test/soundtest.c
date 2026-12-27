/* PC: the car's prompt connection is kept over the short pause between two parts of one announcement
 * (Waze, car 2026-12-25: parts 1.5 s apart; the music came up in between). Uses test/fakesound.exe as the player. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "../aa.h"
#include "../sound.h"
static double t0;
double aa_uptime(void) { return GetTickCount() / 1000.0 - t0; }
void aa_log(const char *f, ...) { va_list a; va_start(a, f); printf("    log %.2f ", aa_uptime()); vprintf(f, a); printf("\n"); va_end(a); }
static int bad;
static void check(const char *w, int ok) { printf("%s %s\n", ok ? "ok  " : "BAD ", w); if (!ok) bad = 1; }
static void speak(double s)             /* s seconds of 16 kHz mono, sent quickly as the phone does */
{
    static unsigned char b[3200]; int i, n = (int)(s * 10); memset(b, 0, sizeof b);
    snd_start(); for (i = 0; i < n; i++) { snd_data(b, sizeof b); Sleep(5); } snd_stop();
}
static int watch(double s)              /* returns 1 if the connection was given up during s seconds */
{
    double e = aa_uptime() + s; int lost = 0;
    while (aa_uptime() < e) { if (!snd_wanted()) lost = 1; Sleep(20); }
    return lost;
}
int main(int c, char **v)
{
    const char *prog[] = { c > 1 ? v[1] : "fakesound.exe", "-r", "44100", "-g", "100", 0 }; int lost; double t;
    t0 = GetTickCount() / 1000.0; snd_setup(prog);
    speak(1.0);
    for (t = aa_uptime(); !snd_wanted() && aa_uptime() - t < 3; ) Sleep(10);     /* the player is ready: we ask the car */
    snd_grant(1);
    lost = watch(1.2);                                  /* the first part plays */
    check("first part: the connection is held while it plays", !lost);
    lost = watch(1.5);                                  /* the pause between the parts */
    check("a pause of 1.5 s inside one announcement: the connection stays (the music stays down)", !lost && snd_wanted());
    speak(1.0); snd_grant(1);
    lost = watch(1.0);
    check("second part plays in the same connection", !lost);
    for (t = aa_uptime(); snd_wanted() && aa_uptime() - t < 8; ) Sleep(20);
    check("after the last part the connection is given back within a few seconds", !snd_wanted());
    printf("RESULT %s\n", bad ? "PROBLEMS" : "all ok");
    return bad;
}
