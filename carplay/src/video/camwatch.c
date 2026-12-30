/* See camwatch.h. Pure logic, tested on the PC (test/camtest.c). */
#include <string.h>
#include "camwatch.h"
#define WAIT_MS  300        /* first try soon after the camera; Audi shows its own menu about then, so it is repeated: */
#define AGAIN_MS 700
#define CLASH_MS 2000       /* camera this soon after our retake: either may have written last */
void cam_line(cam_t *c, const char *s, long now)
{
    if (!strstr(s, "videoctrl:")) return;
    if (strstr(s, "VP0: source changed to")) c->up = 1;
    else if (c->up && strstr(s, "VP1: vcap disabled")) { c->up = 0; c->off_at = now; }
    if (strstr(s, "VP1: vcap enabled")) c->on_at = now;
    else if (strstr(s, "VP1: vcap disabled")) c->on_at = 0;
}
int cam_step(cam_t *c, long now)
{
    if (c->up) {
        int clash = c->retook && now - c->took_at < CLASH_MS;
        if (c->held) return CAM_NOTHING;
        c->held = 1; c->retook = 0;
        return clash ? CAM_GIVE_AGAIN : CAM_GIVE;
    }
    if (c->held) {
        if (now - c->off_at < WAIT_MS) return CAM_NOTHING;
        c->held = 0; c->retook = 1; c->took_at = now;
        return CAM_TAKE;
    }
    if (c->retook == 1 && now - c->took_at >= AGAIN_MS) { c->retook = 2; return CAM_SHOW_AGAIN; }
    if (c->retook == 2 && now - c->took_at >= CLASH_MS) { c->retook = 0; return CAM_SHOW_AGAIN; }
    return CAM_NOTHING;
}
