/* aareplay FILE.h264 LIVEPATH [SECONDS] [FPS]: offers a recorded phone stream as the live file, in real time, repeating.
 * For testing the MMI's player without a phone. Needs the recording to start with a key frame. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../livefile.h"
static double up(void) { struct timespec t; static double z; double v; clock_gettime(CLOCK_MONOTONIC, &t); v = t.tv_sec + t.tv_nsec / 1e9; if (!z) z = v; return v - z; }
static void lg(const char *f, ...) { va_list v; va_start(v, f); printf("%8.3f ", up()); vprintf(f, v); printf("\n"); fflush(stdout); va_end(v); }
int main(int c, char **v)
{
    FILE *f; unsigned char *d; long n, p, s = 0, i; int secs = c > 3 ? atoi(v[3]) : 120, fps = c > 4 ? atoi(v[4]) : 30; double next = 0;
    if (c < 3 || !(f = fopen(v[1], "rb"))) { fprintf(stderr, "aareplay FILE.h264 LIVEPATH [SECONDS] [FPS]\n"); return 2; }
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); d = malloc((size_t)n);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);
    if (livefile_start(v[2], 720, 432, fps, 6, lg)) return 1;
    lg("replaying %ld KB for %d s", n / 1024, secs);
    while (up() < secs) {
        for (p = 0; p < n && up() < secs; p = i) {
            int vcl = 0;
            for (i = p; i < n && !vcl; ) {          /* one frame with the parameter sets before it */
                long a = i + 3, e; if (d[i + 2] == 0) a++;
                vcl = (d[a] & 31) == 1 || (d[a] & 31) == 5;
                for (e = a; e + 3 < n && !(d[e] == 0 && d[e + 1] == 0 && d[e + 2] <= 1); e++) ;
                i = e + 3 >= n ? n : e;
            }
            livefile_push(d + p, (int)(i - p)); s++;
            next += 1.0 / 30; while (up() < next) usleep(4000);
            if (livefile_want_key()) { lg("player wants a key frame: starting the recording again"); break; }
        }
    }
    livefile_stop(); lg("done, %ld frames sent", s);
    return 0;
}
