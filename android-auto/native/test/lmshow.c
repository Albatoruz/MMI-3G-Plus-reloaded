/* lmshow ID [ID...]   show these layers (16 = Audi's menu, 37 = file video)
 * lmshow --video      file video with its video input switched on (needed after the reversing camera)
 * lmshow --weave|--bob  all lines | every second line of the video
 * lmshow --shot FILE  screenshot of the front display */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../lmshow.h"
int main(int c, char **v)
{
    int ids[8], n = 0, i;
    if (c == 3 && !strcmp(v[1], "--shot")) {
        if (lm_screenshot(v[2]) < 0) { printf("screenshot: %s\n", strerror(errno)); return 1; }
        printf("screenshot asked for: %s\n", v[2]); return 0;
    }
    if (c == 2 && (!strcmp(v[1], "--weave") || !strcmp(v[1], "--bob"))) {
        if (video_mode(v[1][2] == 'w') < 0) { printf("mode: %s\n", strerror(errno)); return 1; }
        printf("mode set\n"); return 0;
    }
    if (c == 2 && !strcmp(v[1], "--video")) {
        i = LM_FILE_VIDEO;
        if (video_input(1) < 0 || lm_show(&i, 1) < 0) { printf("video: %s\n", strerror(errno)); return 1; }
        printf("video shown\n"); return 0;
    }
    for (i = 1; i < c && n < 8; i++) if ((ids[n] = atoi(v[i])) > 0) n++;
    if (!n || n != c - 1) { printf("usage: lmshow ID [ID...] | --shot FILE\n"); return 2; }
    if (lm_show(ids, n) < 0) { printf("show: %s\n", strerror(errno)); return 1; }
    printf("shown\n"); return 0;
}
