/* PC test of camwatch.c: a pretend MMI with a shared input; checks that the camera always wins. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../camwatch.h"
static int bad; static void ck(const char *w, int ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", w); bad += !ok; }
#define UP(t)  cam_line(&c, "dev-videoctrl: VP0: source changed to 1", t)
#define OFF(t) cam_line(&c, "dev-videoctrl: VP1: vcap disabled", t)
int main(void)
{
    cam_t c = {0}; long t; int i, a, w = 800, src = 1, real = 0, violations = 0, stuck = 0, lost = 0; long idle = 0;
    ck("nothing without a camera", cam_step(&c, 0) == CAM_NOTHING);
    cam_line(&c, "dev-videoctrl: VP1: vcap disabled", 5); ck("our own switching off is not a camera", !c.up && !c.held);
    cam_line(&c, "other: VP0: source changed to 1", 5); ck("other programs' lines are ignored", !c.up);
    UP(100); ck("camera on: give at once", cam_step(&c, 100) == CAM_GIVE); ck("then hands off", cam_step(&c, 9000) == CAM_NOTHING);
    OFF(9000); ck("not at once after it", cam_step(&c, 9200) == CAM_NOTHING); ck("back after 0.3 s", cam_step(&c, 9300) == CAM_TAKE);
    ck("shown again after 0.7 and 2 s", cam_step(&c, 9900) == CAM_NOTHING && cam_step(&c, 10000) == CAM_SHOW_AGAIN && cam_step(&c, 11200) == CAM_NOTHING && cam_step(&c, 11300) == CAM_SHOW_AGAIN && cam_step(&c, 11400) == CAM_NOTHING);
    UP(13000); cam_step(&c, 13000); OFF(14000); UP(14200); ck("off and on again within 0.3 s: stays given", cam_step(&c, 14300) == CAM_NOTHING && cam_step(&c, 16000) == CAM_NOTHING);
    OFF(17000); ck("back", cam_step(&c, 18000) == CAM_TAKE); UP(18500); ck("camera right after our retake: set it again", cam_step(&c, 18600) == CAM_GIVE_AGAIN); OFF(19000); cam_step(&c, 21000);
    memset(&c, 0, sizeof c); UP(0); OFF(1); UP(2); c.held = 1; ck("camera already on at our start: wait", cam_step(&c, 50) == CAM_NOTHING); OFF(100); ck("then take", cam_step(&c, 1100) == CAM_TAKE);
    /* random button presses, 2 million steps of 100 ms; the log is read one step late */
    memset(&c, 0, sizeof c); srand(7);
    for (i = 0, t = 0; i < 2000000; i++, t += 100) {
        int prev = real; if (rand() % 30 == 0) real = !real;
        if (prev != real) idle = 0; else idle += 100;
        if (real && !prev) src = 0; if (!real && prev) src = -1;
        a = cam_step(&c, t);
        if (a == CAM_GIVE || a == CAM_GIVE_AGAIN) w = 720;
        if (a == CAM_GIVE_AGAIN && c.up) src = 0;
        if (a == CAM_TAKE) { w = 800; src = 1; }
        if (prev != real) { if (real) UP(t); else OFF(t); }
        if (real && idle >= 300 && (w != 720 || src != 0)) violations++;
        if (!real && idle >= 700 && (w != 800 || src != 1)) lost++;
        if (real && !c.up && idle > 300) stuck++;
    }
    ck("2 million steps: camera never without its input for longer than 0.3 s", violations == 0); ck("Android Auto always comes back within 0.7 s", lost == 0); ck("camera never missed", stuck == 0);
    printf(bad ? "RESULT %d failed\n" : "RESULT all ok\n", bad); return bad != 0;
}
