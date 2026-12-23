/* aaplay FILE [--output URL] [--seconds N] [--show] [--menu] [--wait N]
 * Plays FILE with our own player in Audi's media engine; the media source (Bluetooth) is not switched.
 *   --output URL  sound output (default: none), e.g. mixer:DSPOUT_TDM2_20
 *   --show        show the video alone while playing, Audi's menu again at the end
 *   --wait N      wait up to N s until FILE exists (live picture: it appears when the phone's video starts)
 *   --menu        with --show: keep the menu layer on top of the video
 * Always ends by itself (default 30 s), on Ctrl-C and on slay/kill. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../iomplay.h"
#include "../lmshow.h"

static volatile sig_atomic_t g_quit;
static void on_sig(int s) { (void)s; g_quit = 1; }

static int step(const char *what, int r)
{
    if (r < 0) printf("%-14s FAILED: %d %s\n", what, errno, strerror(errno));
    else printf("%-14s ok (%d)\n", what, r);
    fflush(stdout);
    return r;
}
static void words(const char *what, const unsigned *w, int n)
{
    int i;
    printf("  %s", what);
    for (i = 0; i < n; i++) printf(" %08x", w[i]);
    printf("\n");
}

/* --free NAME: stop a player of ours that a stuck program left behind, so the video decoder is free again */
static int free_player(const char *name)
{
    char p[128]; int fd;
    snprintf(p, sizeof p, "/dev/io-media/graphs/trackplayer/%s", name);
    fd = step("open player", open(p, O_RDWR));
    if (fd < 0) return 1;
    step("stop", iom_stop(fd)); step("close file", iom_input_off(fd)); close(fd);
    return 0;
}

int main(int c, char **v)
{
    const char *name = "appconnect";
    const char *file = NULL, *out = NULL;
    int secs = 30, show = 0, menu = 0, wait = 0, i, fd, shown = 0, vin = 0, tick = 0, rc = 1;
    unsigned st[6], tm[8], er[4], last[6];
    time_t end;
    for (i = 1; i < c; i++) {
        if (!strcmp(v[i], "--output") && i + 1 < c) out = v[++i];
        else if (!strcmp(v[i], "--seconds") && i + 1 < c) secs = atoi(v[++i]);
        else if (!strcmp(v[i], "--wait") && i + 1 < c) wait = atoi(v[++i]);
        else if (!strcmp(v[i], "--name") && i + 1 < c) name = v[++i];
        else if (!strcmp(v[i], "--free") && i + 1 < c) return free_player(v[++i]);
        else if (!strcmp(v[i], "--show")) show = 1;
        else if (!strcmp(v[i], "--menu")) menu = 1;
        else if (v[i][0] != '-' && !file) file = v[i];
        else { printf("unknown option %s\n", v[i]); return 2; }
    }
    if (!file || secs < 1) { printf("usage: aaplay FILE [--output URL] [--seconds N] [--show] [--menu] [--wait N]\n"); return 2; }
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGHUP, on_sig);

    { struct stat sb;
      for (end = time(NULL) + wait; stat(file, &sb) < 0; sleep(1))
          if (g_quit || time(NULL) >= end) { printf("no file %s\n", file); return 1; } }
    fd = step("create player", iom_open(name));
    if (fd < 0) return 1;
    if (out && step("sound output", iom_output(fd, out)) < 0) goto done;
    if (step("open file", iom_input(fd, file, 1)) < 0) goto done;
    if (step("play", iom_play(fd)) < 0) goto done;
    if (show) {
        int l[2], n = 0;
        if (menu) l[n++] = LM_HMI;
        l[n++] = LM_FILE_VIDEO;
        vin = step("video input on", video_input(1)) == 0;
        shown = step("show video", lm_show(l, n)) == 0;
    }
    rc = 0;
    memset(last, 0xff, sizeof last);
    for (end = time(NULL) + secs; !g_quit && time(NULL) < end; ) {
        if (iom_status(fd, st) == 0 && memcmp(st, last, sizeof st)) { words("status", st, 6); memcpy(last, st, sizeof st); }
        fflush(stdout);
        if (++tick % 3 == 0) { struct stat sb; if (stat(file, &sb) < 0) { printf("file is gone: the phone's session ended\n"); break; } }
        sleep(1);
    }
    if (iom_time(fd, tm) == 0) words("time", tm, 8);
done:
    if (iom_error(fd, er) == 0) words("last error", er, 4);
    if (shown) { int h = LM_HMI; step("show menu", lm_show(&h, 1)); }
    if (vin) step("video input off", video_input(0));
    step("stop", iom_stop(fd));
    step("close file", iom_input_off(fd));
    close(fd);
    return rc;
}
