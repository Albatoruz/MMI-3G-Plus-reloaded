/* See lmshow.h. From layermanagerV2 (K0942_4, work/ghidra/lm.c): DEVCTL_SHOW_DISPLAYABLES takes
 * { display, count, layer ids... } (at least 12 bytes); text commands are written to the same device. */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "lmshow.h"

#define LM_DEV   "/dev/layermanager"
#define LM_SHOW  ((int)0x800c0505)
#define LM_MAX   8

int lm_show(const int *layers, int n)
{
    unsigned m[2 + LM_MAX];
    int fd, i, e;
    if (n < 1 || n > LM_MAX) { errno = EINVAL; return -1; }
    m[0] = 0; m[1] = n;
    for (i = 0; i < n; i++) m[2 + i] = layers[i];
    fd = open(LM_DEV, O_RDWR);
    if (fd < 0) return -1;
    e = devctl(fd, LM_SHOW, m, (2 + n) * sizeof m[0], NULL);
    close(fd);
    if (e != EOK) { errno = e; return -1; }
    return 0;
}

/* /dev/videoctrl (dev-videoctrl, K0942_4): each setting is { input, value... }, 0x80040507 { 0 } applies them.
 * Input 1 source 1 = the media engine's decoder (/etc/videoctrl-Audi3G.cfg). Values from Audi's own playback log:
 * source 1, PAL_BGHID (1), viewport 0,0,720,576, dimension 720x576, BOB (0), neutral picture. */
int video_input(int on)
{
    static const struct { int cmd, n; unsigned w[5]; } set[] = {
        { (int)0x80080501, 2, { 1, 1 } },                   /* source */
        { (int)0x80080500, 2, { 1, 1 } },                   /* standard */
        { (int)0x80140509, 5, { 1, 0, 0, 720, 576 } },      /* viewport */
        { (int)0x800c050a, 3, { 1, 720, 576 } },            /* dimension */
        { (int)0x8008050c, 2, { 1, 0 } },                   /* mode */
        { (int)0x80080502, 2, { 1, 0 } },                   /* brightness */
        { (int)0x80080503, 2, { 1, 0 } },                   /* contrast */
        { (int)0x80080504, 2, { 1, 0 } },                   /* saturation */
    };
    unsigned m[5]; unsigned i; int e = EOK, fd = open("/dev/videoctrl", O_RDWR);
    if (fd < 0) return -1;
    for (i = 0; on && i < sizeof set / sizeof set[0] && e == EOK; i++) {
        memcpy(m, set[i].w, sizeof m);
        e = devctl(fd, set[i].cmd, m, set[i].n * sizeof m[0], NULL);
    }
    m[0] = 1; m[1] = on ? 1 : 0;
    if (e == EOK) e = devctl(fd, (int)0x8008050b, m, 8, NULL);      /* on / off */
    m[0] = 0;      /* 0 = answer when done; 1 = NEVER answers: the caller hangs and cannot even be killed */
    if (e == EOK) e = devctl(fd, (int)0x80040507, m, 4, NULL);      /* apply */
    close(fd);
    if (e != EOK) { errno = e; return -1; }
    return 0;
}

int video_camera(void)
{
    static const struct { int cmd, n; unsigned w[5]; } set[] = {
        { (int)0x80080501, 2, { 1, 0 } },                   /* source */
        { (int)0x80140509, 5, { 1, 6, 0, 708, 480 } },      /* viewport */
        { (int)0x800c050a, 3, { 1, 720, 480 } },            /* dimension */
        { (int)0x8008050c, 2, { 1, 1 } },                   /* mode WEAVE */
        { (int)0x8008050b, 2, { 1, 1 } },                   /* on */
        { (int)0x80040507, 1, { 0 } },                      /* apply, answer when done */
    };
    unsigned m[5], i; int e = EOK, fd = open("/dev/videoctrl", O_RDWR);
    if (fd < 0) return -1;
    for (i = 0; i < sizeof set / sizeof set[0] && e == EOK; i++) { memcpy(m, set[i].w, sizeof m); e = devctl(fd, set[i].cmd, m, set[i].n * sizeof m[0], NULL); }
    close(fd);
    if (e != EOK) { errno = e; return -1; }
    return 0;
}

int video_mode(int mode)
{
    unsigned m[2]; int e, fd = open("/dev/videoctrl", O_RDWR);
    if (fd < 0) return -1;
    m[0] = 1; m[1] = mode;
    e = devctl(fd, (int)0x8008050c, m, 8, NULL);
    m[0] = 0;
    if (e == EOK) e = devctl(fd, (int)0x80040507, m, 4, NULL);
    close(fd);
    if (e != EOK) { errno = e; return -1; }
    return 0;
}

int lm_screenshot(const char *file)
{
    char cmd[256];
    int fd, n, r, e;
    n = snprintf(cmd, sizeof cmd, "s-shot 0 %s", file);
    if (n >= (int)sizeof cmd) { errno = ENAMETOOLONG; return -1; }
    fd = open(LM_DEV, O_RDWR);
    if (fd < 0) return -1;
    r = write(fd, cmd, n + 1);
    e = errno; close(fd); errno = e;
    return r < 0 ? -1 : 0;
}
