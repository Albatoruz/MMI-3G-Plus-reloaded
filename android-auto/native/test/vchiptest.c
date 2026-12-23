/* Parked test of the video chip at 800x480 (docs/VIDEO-CHIP-TEST.md). Changes RAM only.
 *   vchiptest check                         read everything, change nothing
 *   vchiptest play BLANK25.mp4 FILE.mp4 [SECONDS] [--bob]
 *   vchiptest live BLANK25.mp4 LIVE.mp4 SECONDS   the phone's live picture: waits up to 5 minutes for the file, ends when it is gone
 *   vchiptest cam SECONDS                   only says when the reversing camera goes on and off, changes nothing
 *   vchiptest menu                          Audi's menu on the screen, unless the camera is on
 *   vchiptest off                           put everything back (also after a crash)
 * play always ends by itself, puts Audi's menu and all values back, also on Ctrl-C, slay and a lost connection. */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../iomplay.h"
#include "../lmshow.h"
#include "../vchip.h"
#include "../camwatch.h"
static volatile sig_atomic_t quit;
static void on_sig(int s) { (void)s; quit = 1; }
static int say(const char *w, int r) { printf("%-24s %s%s\n", w, r < 0 ? "FAILED: " : "ok", r < 0 ? strerror(errno) : ""); return r; }
static int start(const char *name, const char *file)
{
    int fd = iom_open(name);
    if (say("player", fd) < 0) return -1;
    if (say(file, iom_input(fd, file, 1)) < 0 || say("play", iom_play(fd)) < 0) { close(fd); return -1; }
    return fd;
}
static void stop(int fd) { iom_stop(fd); iom_input_off(fd); close(fd); }
/* short 25 fps film, not shown: makes the media engine set up its capture afresh */
static int blank(const char *file, int secs)
{
    int fd = start("aa_vchip_blank", file), i;
    if (fd < 0) return -1;
    for (i = 0; i < secs * 5; i++) usleep(200000);
    stop(fd); usleep(300000);
    return 0;
}
static cam_t cam;
static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000L + t.tv_nsec / 1000000; }
/* 1 = the camera is on (or its log cannot be read: then never touch what it uses) */
static int camera(void) { return cam_poll(&cam, ms(), 1) < 0 || cam.up; }
/* Android Auto's picture onto the screen. Looks for the camera before every step; 1 = the camera came, stopped */
static int take_screen(int fd, int vid, int weave, const int *src, const int *dst)
{
    if (camera()) return 1;
    vc_capture(1); iom_rect(fd, src, dst);
    if (camera()) return 1;
    if (video_input(1) < 0) say("video input", -1);
    if (camera()) return 1;
    if (video_mode(weave) < 0) say("line mode", -1);
    if (camera()) return 1;
    if (lm_show(&vid, 1) < 0) say("show video", -1);
    return camera();
}
int main(int c, char **v)
{
    static const int src[4] = { 0, 0, 720, 480 }; int dst[4] = { 14, 6, 881, 480 };   /* the user's size, live Android Auto 2026-12-23 */
    static const int cam_layers[2] = { LM_HMI, LM_CAMERA }; int live, n = 0, a, tick; struct stat sb; int secs = 25, weave = 1, fd = -1, i, shown = 0, vin = 0, rect = 0, rc = 1, menu = LM_HMI, vid = LM_FILE_VIDEO; time_t end; unsigned last[8] = { 0 }, t[8], e[4];
    setvbuf(stdout, 0, _IOLBF, 0);
    if (c == 2 && !strcmp(v[1], "check")) return vc_open() || vc_check();
    if (c == 3 && !strcmp(v[1], "cam")) {
        if (cam_open()) { say("system log", -1); return 1; }
        i = camera(); printf("camera is %s now\n", i ? "ON" : "off");
        for (end = time(0) + atoi(v[2]); time(0) < end; usleep(100000)) camera();
        printf("watching ended\n"); return 0;
    }
    if (c == 2 && !strcmp(v[1], "menu")) {      /* Audi's menu, unless the camera is on */
        if (cam_open() || camera()) { printf("the camera is on or unknown: screen left alone\n"); return 0; }
        return say("Audi's menu", lm_show(&menu, 1)) < 0;
    }
    if (c == 2 && !strcmp(v[1], "off")) {
        if (vc_open()) return 1;
        if ((fd = iom_open("aa_vchip_off")) >= 0) { say("picture place", iom_rect(fd, 0, 0)); close(fd); }
        return vc_all_off();
    }
    live = c > 3 && !strcmp(v[1], "live");
    if (c < 4 || (!live && strcmp(v[1], "play"))) { printf("vchiptest check | play BLANK25 FILE [SECONDS] [--bob] | live BLANK25 FILE SECONDS | off\n"); return 2; }
    for (i = 4; i < c; i++) if (!strcmp(v[i], "--bob")) weave = 0; else secs = atoi(v[i]);
    if (secs < 5 || secs > (live ? 1140 : 120)) secs = 25;
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGHUP, on_sig); signal(SIGPIPE, SIG_IGN);
    if (live) { printf("waiting for the phone's picture\n"); for (end = time(0) + 300; stat(v[3], &sb) < 0; sleep(1)) if (quit || time(0) >= end) { printf("no live picture came, nothing changed\n"); return 1; } }
    if (access(v[2], R_OK) || access(v[3], R_OK)) { printf("video files missing\n"); return 1; }
    if (cam_open()) { say("system log", -1); printf("not started, nothing changed\n"); return 1; }
    camera();
    if (vc_open() || vc_check()) { printf("not started, nothing changed\n"); return 1; }
    if (blank(v[2], 3)) return 1;
    if (quit || vc_width_check(1) || vc_dsp_on(1)) goto back;
    if ((fd = start("aa_vchip", v[3])) < 0) goto back;
    rect = say("picture place", iom_rect(fd, src, dst)) == 0;
    sleep(1);
    vin = shown = 1;
    if (take_screen(fd, vid, weave, src, dst)) { cam.up = 1; cam.retook = 1; cam.took_at = ms(); printf("the camera is on: waiting\n"); }   /* the loop gives it its input */
    else printf("Android Auto is on the screen\n");
    vc_idle(); rc = 0;
    for (end = time(0) + secs, tick = 1; !quit && time(0) < end; tick++) {
        usleep(100000);
        if (cam_poll(&cam, ms(), 1) < 0) { printf("system log lost: stopping\n"); break; }
        a = cam_step(&cam, ms());
        if (a == CAM_GIVE || a == CAM_GIVE_AGAIN) {
            vc_capture(0);
            if (a == CAM_GIVE_AGAIN) { say("camera's input set again", video_camera()); say("camera shown again", lm_show(cam_layers, 2)); }
        } else if (a == CAM_TAKE) {
            if (take_screen(fd, vid, weave, src, dst)) { cam.up = 1; cam.held = 0; cam.retook = 1; cam.took_at = ms(); }
            else printf("Android Auto is back on the screen\n");
        } else if (a == CAM_SHOW_AGAIN && !camera()) lm_show(&vid, 1);
        if (tick % 10) continue;
        if (cam.up || cam.held) { if (cam.up) vc_capture(0); if (live && stat(v[3], &sb) < 0) { printf("the live picture ended\n"); break; } continue; }
        vc_capture(1);
        if (live && stat(v[3], &sb) < 0) { printf("the live picture ended\n"); break; }
        /* Audi's player forgets the place when the phone starts its picture anew (seen in the car 2026-12-23): send it again */
        if (live && (++n < 20 || n % 5 == 0)) iom_rect(fd, src, dst);
        if (live && n % 10) continue;
        if (iom_time(fd, t) == 0) { printf("free %3d %%  time", vc_idle()); for (i = 0; i < 8; i++) printf(" %x", t[i]); printf("%s\n", memcmp(t, last, sizeof t) ? "" : "  STANDS STILL"); memcpy(last, t, sizeof t); }
    }
    if (iom_error(fd, e) == 0) printf("last error %x %x %x %x\n", e[0], e[1], e[2], e[3]);
back:
    /* never touch the screen or the shared input while the camera is on: it went black that way (2026-12-23) */
    if (shown && !camera()) say("Audi's menu", lm_show(&menu, 1));
    if (rect) say("picture place back", iom_rect(fd, 0, 0));
    if (vin && !camera()) say("video input off", video_input(0));
    if (vin && camera()) {      /* on before or during these steps: make sure that it has everything */
        printf("the camera is on\n"); vc_capture(0);
        say("camera's input set again", video_camera()); say("camera shown again", lm_show(cam_layers, 2));
    }
    if (fd >= 0) stop(fd);
    usleep(300000);
    if (vc_all_off()) rc = 3;
    if (fd >= 0) blank(v[2], 3);
    printf("finished, result %d\n", rc);
    return rc;
}
