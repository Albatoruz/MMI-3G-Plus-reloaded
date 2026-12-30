/* The live film with iPhone-style pictures (High, CABAC): pushed as a phone would, with gaps, read as Audi's player reads it.
 *   test_live FILM.h264 FILM.yuv PLAYER.h264 EXPECTED.yuv [pictures]
 * Writes what the video chip gets from the player, and the pictures that have to come out of it (black first, repeats where the
 * phone was late), for dsp/sim/audi_link: together the way from the phone's bytes to the finished picture. */
#include "cp_video.h"
#include "avilive.h"
#include "../dsp/cp_dress.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PIC (800 * 480 * 3 / 2)
static unsigned be(const unsigned char *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static unsigned char film[64 * 1024 * 1024], *pic, *b; static long nf;
static void drain(struct cp_video *s) { long r; while (nf + 65536 < (long)sizeof film && (r = cp_video_read(s, nf, film + nf, 65536)) > 0) nf += r; }
int main(int c, char **v)
{
    FILE *f, *y, *o, *e; long n, i, a = 0, shown, bad, at = 0, out = 0, rep = 0; int slice = 0, pics = 0, max, playing = 0, wrong = 0; long long now = 0; struct cp_video *s;
    if (c < 5) return 2;
    max = c > 5 ? atoi(v[5]) : 40; f = fopen(v[1], "rb"); y = fopen(v[2], "rb"); o = fopen(v[3], "wb"); e = fopen(v[4], "wb"); if (!f || !y || !o || !e) return 2;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc(n); pic = malloc(PIC); if (fread(b, 1, n, f) != (size_t)n) return 2;
    s = cp_video_open(800, 480, 30);
    for (i = 0; i <= n && pics < max; i++) {
        int st = i + 3 < n && !b[i] && !b[i + 1] && b[i + 2] == 1, t = st ? b[i + 3] & 31 : 0;
        if (i == n || (st && slice && ((t != 1 && t != 5) || b[i + 4] & 0x80))) {
            if (cp_video_push_au(s, b + a, (int)(i - a))) { printf("  picture %d refused\n", pics); wrong++; }
            if (!playing && cp_video_ready(s)) { cp_video_play(s, now); playing = 1; a = 0; i = -1; slice = 0; cp_video_tick(s, now); drain(s); continue; }
            a = i; slice = 0; pics++; now += pics % 7 == 3 ? 100000 : 33334; cp_video_tick(s, now); drain(s);          /* sometimes the phone is late */
        }
        if (st) { slice |= t == 1 || t == 5; i += 2; }
    }
    cp_video_counts(s, &shown, &bad);
    /* the film as the player takes it apart */
    { unsigned char *m, *k; int l;
      for (m = film; m < film + 4096 && memcmp(m, "avcC", 4); m++) ;
      if (m == film + 4096) { printf("RESULT: FAIL (no index)\n"); return 1; }
      k = m + 10; l = k[0] << 8 | k[1]; fwrite("\0\0\0\1", 1, 4, o); fwrite(k + 2, 1, l, o); if (k[3] != 66) { printf("  the player would see profile %d\n", k[3]); wrong++; }
      k += 2 + l + 1; l = k[0] << 8 | k[1]; fwrite("\0\0\0\1", 1, 4, o); fwrite(k + 2, 1, l, o);
      while (at + 8 < nf && memcmp(film + at + 4, "mdat", 4)) at += be(film + at); at += 8; }
    memset(pic, 16, 384000); memset(pic + 384000, 128, PIC - 384000);
    while (at + avilive_sample <= nf) {
        long p = at; int again = 0;
        while (p < at + avilive_sample) { unsigned l = be(film + p); if (!l || p + 4 + l > at + avilive_sample) { printf("  a sample does not add up\n"); wrong++; break; }
            fwrite("\0\0\0\1", 1, 4, o); fwrite(film + p + 4, 1, l, o); if (l >= CP_REPEAT_LEN && !memcmp(film + p + 4, CP_REPEAT_NAL, CP_REPEAT_LEN)) again = 1; p += 4 + l; }
        if (again) rep++; else if (fread(pic, 1, PIC, y) != PIC) break;
        fwrite(pic, 1, PIC, e); out++; at += avilive_sample;
    }
    printf("  %d pictures from the phone, %ld in the film, %ld unusable; film: %ld pictures, %ld of them repeats\n", pics, shown, bad, out, rep);
    if (bad || shown < pics - 6 || rep < 3 || out != shown + rep) wrong++;
    fclose(o); fclose(e); printf("RESULT: %s\n", wrong ? "FAIL" : "PASS"); return wrong != 0;
}
