/* CarPlay picture path on the PC: a REAL recorded Baseline stream must come out as a film that can be played,
 * and the kind of stream iPhones send (High, CABAC) is recognised. The High films are tested in test_live.c.
 *   test_video [FILE.h264]     No chip here: this does not prove a picture in the car. */
#include "cp_video.h"
#include "cp_h264.h"
#include "avilive.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fails;
static void ok(const char *w, int y) { printf("  %-62s %s\n", w, y ? "ok" : "FAIL"); if (!y) fails++; }
int main(int c, char **v)
{
    const char *name = c > 1 ? v[1] : "../work/car-test1/aa-run1/video.h264";
    /* parameter sets as an iPhone sends them: profile 100, CABAC bit set (PPS: ue 0, ue 0, 1) */
    static const unsigned char high[] = { 0,0,0,1, 0x67, 100, 0, 31, 0xac, 0, 0,0,0,1, 0x68, 0xee, 0x3c, 0x80 };
    static const unsigned char basecabac[] = { 0,0,0,1, 0x67, 66, 0, 31, 0xac, 0, 0,0,0,1, 0x68, 0xee, 0x3c, 0x80 };
    struct cp_h264_kind k; struct cp_video *s; unsigned char *b, out[8192]; FILE *f; long n, i, a = 0, r, off = 0; int slice = 0, pics = 0, moov = 0, playing = 0; long shown, bad;
    printf("== CarPlay picture path, stream %s\n", name);
    cp_h264_kind_init(&k); cp_h264_look(&k, high, sizeof high);
    ok("High + CABAC is recognised", k.profile == 100 && k.cabac == 1 && cp_h264_audi_ok(&k) == 0);
    cp_h264_kind_init(&k); cp_h264_look(&k, basecabac, sizeof basecabac);
    ok("CABAC alone is recognised too", cp_h264_audi_ok(&k) == 0);
    if (!(f = fopen(name, "rb"))) { printf("RESULT: FAIL (no recorded stream)\n"); return 1; }
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc(n); if (!b || fread(b, 1, n, f) != (size_t)n) return 1; fclose(f);
    s = cp_video_open(800, 480, 30);
    for (i = 0; i <= n && pics < 300; i++) {
        int st = i + 3 < n && !b[i] && !b[i + 1] && b[i + 2] == 1;
        if (i == n || (st && slice)) {
            if (cp_video_push_au(s, b + a, (int)(i - a)) != 0) { ok("every picture taken", 0); break; }
            if (!playing && cp_video_ready(s)) {       /* the player opens the film; the phone sends its first picture again */
                cp_video_play(s, 0); playing = 1; a = 0; i = -1; slice = 0; continue;
            }
            a = i; slice = 0; pics++; if (playing) cp_video_tick(s, pics * 33334LL);
            while (playing && (r = cp_video_read(s, off, out, sizeof out)) > 0) {
                long q; if (!off) ok("starts like an MP4 film", !memcmp(out + 4, "ftyp", 4));
                for (q = 0; q + 4 <= r; q++) if (!memcmp(out + q, "moov", 4)) moov = 1;
                off += r;
            }
            if (playing && r != AVILIVE_WAIT) { ok("film can be read without a gap", 0); break; }
        }
        if (st) { int t = b[i + 3] & 31; if (t == 1 || t == 5) slice = 1; i += 2; }
    }
    cp_video_counts(s, &shown, &bad);
    printf("  %d pictures in, %ld in the film, %ld unusable, %ld bytes of film\n", pics, shown, bad, off);
    ok("the film is ready and has its index", cp_video_ready(s) && moov);
    ok("the phone's pictures are in the film (all but the last few)", pics == 300 && shown >= 285);
    ok("no picture unusable or too big", bad == 0 && cp_video_too_big(s) == 0);
    cp_video_close(s); free(b);
    printf("RESULT: %s\n", fails ? "FAIL" : "PASS (format check and film; the chip itself is only in the car)");
    return fails != 0;
}
