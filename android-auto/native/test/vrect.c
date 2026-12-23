/* vrect PLAYER SX1 SY1 SX2 SY2 DX1 DY1 DX2 DY2   place of the running video: which part of the picture, where on the screen
 * vrect PLAYER default                           Audi's own place. Nothing else is changed. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../iomplay.h"
int main(int c, char **v)
{
    char p[128]; int m[8], i, fd, r;
    if (c != 3 && c != 10) { printf("vrect PLAYER default | 8 numbers\n"); return 2; }
    for (i = 0; c == 10 && i < 8; i++) { m[i] = atoi(v[i + 2]); if (m[i] < 0 || m[i] > 1200) { printf("number out of range\n"); return 2; } }
    snprintf(p, sizeof p, "/dev/io-media/graphs/trackplayer/%s", v[1]);
    if ((fd = open(p, O_RDWR)) < 0) { printf("player %s: %s\n", v[1], strerror(errno)); return 1; }
    r = iom_rect(fd, c == 3 ? 0 : m, c == 3 ? 0 : m + 4);
    printf("place: %s\n", r < 0 ? strerror(errno) : "ok"); close(fd);
    return r < 0;
}
