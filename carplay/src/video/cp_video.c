#include "cp_video.h"
#include "avilive.h"
#include "cp_h264.h"

#include <stdio.h>
#include <stdlib.h>

/* avilive wants a printf-style logger; keep it quiet by default (the stack logs the milestones). */
static void quiet(const char *f, ...) { (void)f; }

struct cp_video {
    avilive_t *a;
    struct cp_h264_kind kind;
};

struct cp_video *cp_video_open(int width, int height, int fps)
{
    struct cp_video *v = calloc(1, sizeof *v);
    if (!v)
        return NULL;
    /* lead of 4 frames matches the Android Auto chip default (docs/VIDEO-CHIP-TEST.md). */
    v->a = avilive_new(width, height, fps > 0 ? fps : 5, 4, quiet);
    cp_h264_kind_init(&v->kind);
    if (!v->a) { free(v); return NULL; }
    /* MP4R: an endless looping file, so Audi's player never runs off the end. */
    avilive_format(v->a, AVILIVE_MP4R, 0);
    return v;
}

int cp_video_push_au(struct cp_video *v, const unsigned char *annexb, int len)
{
    if (!v || !v->a) return -1;
    { long s, e, e2; cp_video_counts(v, &s, &e); cp_h264_look(&v->kind, annexb, len); avilive_push(v->a, annexb, len); cp_video_counts(v, &s, &e2); return e2 > e ? -1 : 0; }
}

int  cp_video_ready(struct cp_video *v)      { return (v && v->a) ? avilive_ready(v->a) : 0; }
void cp_video_play(struct cp_video *v, long long now_us) { if (v && v->a) avilive_restart(v->a, now_us); }
void cp_video_counts(struct cp_video *v, long *shown, long *errors)
{
    char t[300]; long all, kb, drop; int w;
    *shown = 0; *errors = -1;
    if (!v || !v->a) return;
    avilive_stats(v->a, t, sizeof t);
    if (sscanf(t, "%ld frames out (%ld from the phone), %ld KB, waiting %d, dropped %ld, errors %ld", &all, shown, &kb, &w, &drop, errors) != 6) *errors = -1;
}
int  cp_video_want_key(struct cp_video *v)   { return (v && v->a) ? avilive_want_key(v->a) : 0; }
void cp_video_tick(struct cp_video *v, long long now_us) { if (v && v->a) avilive_tick(v->a, now_us); }
long cp_video_read(struct cp_video *v, long off, unsigned char *buf, long n)
{ return (v && v->a) ? avilive_read(v->a, off, buf, n) : -1; }
long cp_video_too_big(struct cp_video *v)    { return (v && v->a) ? avilive_too_big(v->a) : 0; }

void cp_video_close(struct cp_video *v)
{ if (v) { if (v->a) avilive_free(v->a); free(v); } }
