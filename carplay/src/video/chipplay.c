/* aa-chip: shows the live picture (a file made by aa-hu) through the MMI's video chip at 800x480. Started by aa-hu (chipctl.c).
 *   aa-chip run BLANK25.mp4 LIVE.mp4      commands on stdin, answers and log on stdout; end of stdin = put everything back and end
 *   aa-chip off                           put the chip's values back (after a crash)
 *   aa-chip menu                          Audi's menu on the screen, unless the reversing camera is on
 * Commands: play (the live file is there), show, hide, again (Audi has changed the screen), window 1/0 (Audi's layer in front), t (sign of life, once a second).
 * Answers:  @unusable, @ready, @shown, @hidden, @lost (no sign of life), @t, @end.
 * Changes RAM only. Facts and car tests: docs/VIDEO-CHIP-TEST.md. While the camera is on, nothing here touches what it uses. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include "iomplay.h"
#include "lmshow.h"
#include "vchip.h"
#include "camwatch.h"
static long renew_s = 19800;          /* the live film ends after 6 hours: start it again before that */
#define RENEW_20  700        /* the older kind (more than 1 GB) ends after 13 minutes */
#define EARLY_S   300       /* sooner while nobody sees it */
#define HOLD_S    300       /* closed: stay ready this long, then give the chip back */
#define ALIVE_MS 6000
static volatile sig_atomic_t quit;
static void on_sig(int s) { (void)s; quit = 1; }
static int say(const char *w, int r) { printf("%-22s %s%s\n", w, r < 0 ? "FAILED: " : "ok", r < 0 ? strerror(errno) : ""); return r; }
static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000L + t.tv_nsec / 1000000; }
static const int src[4] = { 0, 0, 720, 480 }, dst[4] = { 14, 6, 881, 480 };      /* the size chosen in the car, 2026-12-23 */
static const int menu = LM_HMI, vid = LM_FILE_VIDEO, cam_layers[2] = { LM_HMI, LM_CAMERA };
static int over;                    /* Audi's small windows (volume, climate) stand in front of our picture */
static int show_video(void) { int l[2] = { LM_HMI, LM_FILE_VIDEO }; return over ? lm_show(l, 2) : lm_show(&vid, 1); }
static const char *film;
static cam_t cam;
static int fd = -1, want, ready, shown, vin, bad;
static long born, last_in, closed_at, hid_at;

static int start(const char *name, const char *file)
{
    int f = iom_open(name);
    if (say("player", f) < 0) return -1;
    if (say(file, iom_input(f, file, 1)) < 0 || say("play", iom_play(f)) < 0) { close(f); return -1; }
    return f;
}
static void stop(int f) { iom_stop(f); iom_input_off(f); close(f); }
/* short 25 fps film, not shown: makes the media engine set up its capture afresh */
static int blank(const char *file, int secs)
{
    int f = start("aa_chip_blank", file), i;
    if (f < 0) return -1;
    for (i = 0; i < secs * 5; i++) usleep(200000);
    stop(f); usleep(300000);
    return 0;
}
/* 1 = the camera is on (or its log cannot be read: then never touch what it uses) */
static int camera(void) { return cam_poll(&cam, ms(), 1) < 0 || cam.up; }
static void give_again(void)
{
    vc_capture(0);
    say("camera's input again", video_camera()); say("camera shown again", lm_show(cam_layers, 2));
}
static int screen_steps(void)      /* 1 = the camera came, stopped */
{
    if (camera()) return 1;
    vc_capture(1); iom_rect(fd, src, dst);
    if (camera()) return 1;
    if (video_input(1) < 0) say("video input", -1);
    vin = 1;
    if (camera()) return 1;
    if (video_mode(1) < 0) say("line mode", -1);
    if (camera()) return 1;
    if (show_video() < 0) say("show video", -1);
    return camera();
}
static void take_screen(void)
{
    int came = screen_steps();
    cam.took_at = ms(); cam.retook = 1;             /* shown twice more, in case Audi's menu comes late */
    if (came) { cam.up = 1; cam.held = 0; return; }  /* cam_step gives the camera its input again */
    if (!shown) { shown = 1; printf("@shown\n"); }
}
static void hide(void)
{
    int was = shown;
    want = shown = over = 0; closed_at = ms(); cam.retook = 0;
    if (was && !camera()) say("Audi's menu", lm_show(&menu, 1));
    if (vin && !camera()) { video_input(0); vin = 0; }
    vc_capture(0);
    if (was && camera()) give_again();              /* it came while we were at it */
    vin = 0; hid_at = ms();
    printf("@hidden\n");
}
static int open_film(void)
{
    {   struct stat st; renew_s = stat(film, &st) == 0 && st.st_size > 1000000000L ? RENEW_20 : 19800; }
    if ((fd = start("aa_chip", film)) < 0) return -1;
    iom_rect(fd, src, dst); born = ms();
    return 0;
}
static int renew(const char *why)
{
    printf("film started again: %s\n", why);
    if (fd >= 0) { stop(fd); fd = -1; usleep(300000); }
    return open_film();
}
static void commands(void)
{
    static char b[256]; static int n; int r; char *e;
    for (;;) {
        r = read(0, b + n, sizeof b - 1 - n);
        if (r == 0) { quit = 1; return; }
        if (r < 0) { if (errno != EAGAIN && errno != EINTR) quit = 1; return; }
        n += r; b[n] = 0; last_in = ms();
        while ((e = strchr(b, '\n')) != 0) {
            *e = 0;
            if (!strcmp(b, "play")) ready = 1;
            else if (!strcmp(b, "show")) want = 1;
            else if (!strcmp(b, "hide")) hide();
            else if (!strcmp(b, "again")) { if (shown && !camera() && !cam.held) show_video(); }
            else if (!strcmp(b, "window 1") || !strcmp(b, "window 0")) { over = b[7] == '1'; if (shown && !camera() && !cam.held) show_video(); }
            else if (!strcmp(b, "t")) printf("@t\n");
            n -= e + 1 - b; memmove(b, e + 1, n + 1);
        }
        if (n >= (int)sizeof b - 1) n = 0;
    }
}
int main(int c, char **v)
{
    unsigned last[8] = { 0 }, t[8]; int rc = 1, a, still = 0, sec = 0, since = 0, film_seen = 0, patched = 0, gone = 0; long next;
    setvbuf(stdout, 0, _IOLBF, 0);
    if (c == 2 && !strcmp(v[1], "menu")) {
        if (cam_open() || camera()) { printf("the camera is on or unknown: screen left alone\n"); return 0; }
        return say("Audi's menu", lm_show(&menu, 1)) < 0;
    }
    if (c == 2 && !strcmp(v[1], "off")) {
        if (vc_open()) return 1;
        if ((a = iom_open("aa_chip_off")) >= 0) { iom_rect(a, 0, 0); close(a); }
        return vc_all_off();
    }
    if (c != 4 || strcmp(v[1], "run")) { printf("aa-chip run BLANK25 LIVE | off | menu\n"); return 2; }
    film = v[3];
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGHUP, on_sig); signal(SIGPIPE, SIG_IGN);
    fcntl(0, F_SETFL, fcntl(0, F_GETFL, 0) | O_NONBLOCK);
    last_in = closed_at = hid_at = ms();
    if (cam_open()) { say("system log", -1); printf("@unusable\n"); return 1; }
    while (camera() && !quit) { commands(); usleep(100000); }       /* first the camera, then we begin */
    if (quit) { printf("@end\n"); return 0; }
    if (access(v[2], R_OK) || vc_open() || vc_check()) { printf("@unusable\n"); return 1; }
    if (blank(v[2], 3)) { printf("@end\n"); return 1; }
    commands();
    if (quit) goto back;
    patched = 1;
    if (vc_width_check(1) || vc_dsp_on(1)) { bad = 1; goto back; }
    printf("@ready\n"); vc_idle(); rc = 0; closed_at = hid_at = ms(); last_in = ms();
    for (next = ms(); !quit; usleep(50000)) {
        long now;
        commands();
        now = ms();
        if (cam_poll(&cam, now, 1) < 0) { printf("system log lost\n"); break; }
        if (shown && now - last_in > ALIVE_MS) { hide(); printf("@lost\n"); }
        if (fd < 0 && ready && !cam.up && open_film()) { rc = 1; break; }
        a = cam_step(&cam, now);
        if (a == CAM_GIVE) vc_capture(0);
        else if (a == CAM_GIVE_AGAIN) give_again();
        else if (shown && a == CAM_TAKE) { take_screen(); since = 0; if (!cam.up) printf("back after the camera\n"); }
        else if (shown && a == CAM_SHOW_AGAIN && !camera()) show_video();
        if (want && !shown && fd >= 0 && !cam.up && !cam.held && now - born >= 1000) { take_screen(); since = 0; }
        /* closed, and somebody else switches the video input on: Audi plays a film. Get out of its way. */
        if (!shown && !want && !cam.up && cam.on_at - hid_at > 300 && now - cam.on_at > 700) { printf("Audi plays a video\n"); film_seen = 1; break; }
        if (!shown && !want && now - closed_at > HOLD_S * 1000L) { printf("closed for a while\n"); break; }
        if (now < next) continue;
        next = now + 1000; sec++;
        if (cam.up) { vc_capture(0); continue; }
        if (cam.held || fd < 0) continue;
        if (now - born > (shown || want ? renew_s : renew_s == RENEW_20 ? EARLY_S : 3600) * 1000L) { since = still = 0; if (renew("time")) { rc = 1; break; } continue; }
        if (!shown) continue;
        vc_capture(1);
        /* Audi's player forgets the place when the phone starts its picture anew (2026-12-23) */
        if (++since < 20 || since % 5 == 0) iom_rect(fd, src, dst);
        if (sec % 2 == 0 && iom_time(fd, t)) {      /* the player does not know our film any more: it has crashed or was restarted (own car, 2026-12-31) */
            int e = errno; if (e == EBADF || e == ESRCH || e == ENXIO) gone = 3; else gone++;
            if (gone >= 3) { printf("Audi's player is gone: %s\n@gone\n", strerror(e)); rc = 4; break; }
        } else if (sec % 2 == 0) {
            gone = 0;
            still = memcmp(t, last, sizeof t) ? 0 : still + 1; memcpy(last, t, sizeof t);
            if (still >= 3) { still = 0; since = 0; if (++bad > 3 || renew("it stood still")) { rc = 1; break; } }
        }
        if (sec % 60 == 0) printf("free %d %%\n", vc_idle());
    }
back:
    if (shown) hide();
    if (gone >= 3) { if (vc_all_off()) printf("NOT everything is back\n"); printf("@end\n"); return rc; }      /* no new film for a player in that state */
    if (fd >= 0) { iom_rect(fd, 0, 0); stop(fd); usleep(300000); }
    if (patched) { if (vc_all_off()) { rc = 3; printf("NOT everything is back\n"); } if (!film_seen) blank(v[2], 3); }
    printf("@end\n");
    return rc;
}
