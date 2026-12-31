/* On the MMI: plays a recorded H.264 file as if a phone sent it: live picture path (cp_video_car), video chip, our decoder. No iPhone.
 *   cp-video-replay FILE.h264 cp-chip blank25.mp4 cpdsp.bin [fps] [seconds] [pause]
 * pause: like an iPhone, which sends only when its screen changes: 30 pictures, then this many seconds nothing (0 = never).
 * One picture at a time, by the clock; asked for a key picture it starts the recording again, as a phone would send a new one. */
#include "cp_video_car.h"
#include "chipctl.h"
#include "cpdsp.h"
#include "aa.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
int main(int c, char **v)
{
    FILE *f; unsigned char *b; long n, i, s = 0; int fps, secs, gap, slice = 0, pics = 0, ev, shown = 0, dead = 0, rounds = 0; double t0, next, seen = 0, said = 0; struct cpd_stat st;
    if (c < 5 || !(f = fopen(v[1], "rb"))) { printf("usage: cp-video-replay FILE.h264 CP-CHIP BLANK.mp4 CPDSP.bin [fps] [seconds]\n"); return 2; }
    fps = c > 5 ? atoi(v[5]) : 30; if (fps < 1 || fps > 60) fps = 30; secs = c > 6 ? atoi(v[6]) : 30; gap = c > 7 ? atoi(v[7]) : 0;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
    if (n < 8 || !(b = malloc(n)) || fread(b, 1, n, f) != (size_t)n) { printf("cannot read the film\n"); return 2; }
    fclose(f);
    if (cp_vcar_start(v[2], v[3], "/fs/cp/LIVE.mp4", v[4]) != 0) { printf("RESULT: picture path did not start\n"); return 1; }
    cp_vcar_show(1); t0 = next = aa_uptime();
    for (i = 0; !dead; i++) {
        int start, t;
        if (i >= n) { i = 0; s = 0; slice = 0; rounds++; }
        start = i + 3 < n && !b[i] && !b[i + 1] && b[i + 2] == 1; t = start ? b[i + 3] & 31 : 0;
        if (i == n - 1 || (start && slice && ((t != 1 && t != 5) || b[i + 4] & 0x80))) {
            cp_vcar_push(b + s, (int)((i == n - 1 ? n : i) - s)); s = i; slice = 0; pics++;
            for (;;) {
                double now; if ((ev = cp_vcar_tick()) != 0) printf("[%.1f] picture %d: chip event %d\n", aa_uptime(), pics, ev);
                if (ev & CHIP_DEAD) dead = 1;
                if (ev & CHIP_SHOWN && !shown) { shown = 1; seen = aa_uptime(); }
                now = aa_uptime();
                if (shown && now - said > 2) { said = now; if (!cp_vcar_status(&st)) printf("[%.1f] decoded %u, repeats %u, errors %u, %u.%u M clocks a picture\n", now, st.pictures, st.repeats, st.errors, cpd_avg(&st) / 10, cpd_avg(&st) % 10); }
                if (dead || now >= next) break;
                usleep(5000);
            }
            next += 1.0 / fps + (gap && pics % 30 == 0 ? gap : 0); if (aa_uptime() - next > 0.5) next = aa_uptime();
            if ((shown && aa_uptime() - seen > secs) || aa_uptime() - t0 > secs + 60) break;
            if (cp_vcar_want_key()) { i = -1; s = 0; slice = 0; rounds++; continue; }
        }
        if (start) { slice |= t == 1 || t == 5; i += 2; }
    }
    if (shown && !cp_vcar_status(&st)) printf("LIVE: %u pictures decoded, %u repeats, %u errors in %.1f s, %u.%u M clocks a picture\n", st.pictures, st.repeats, st.errors, aa_uptime() - seen, cpd_avg(&st) / 10, cpd_avg(&st) % 10);
    cp_vcar_stop();
    printf("RESULT: %s; %d pictures sent, recording started %d times\n", dead ? "the video chip gave up" : shown ? "live picture shown" : "no picture", pics, rounds + 1);
    return dead || !shown;
}
