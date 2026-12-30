/* Host-only substitute for the MMI display, camera and read-only input. */
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "camwatch.h"
#include "lmfb.h"
#include "lmshow.h"

int __real_open(const char *, int, ...);
int __wrap_open(const char *file, int flags, ...)
{
    if (strstr(file, "/carplay.wav") && (flags & O_CREAT)) return __real_open(file,flags,0600);
    assert(!strcmp(file, "/dev/ipc/ch8") && flags == (O_RDONLY | O_CLOEXEC));
    int fd = atoi(getenv("BUTTON_FD"));
    assert(fcntl(fd, F_SETFD, FD_CLOEXEC) == 0);
    return fd;
}
int cam_open(void) { return 0; }
int cam_poll(cam_t *cam, long now, int verbose)
{
    cam->up = !access("camera", F_OK);
    return 0;
}
int lmfb_open(lmfb_t *fb, int id, int w, int h, unsigned flags)
{
    for (int i=0; i<2; ++i) {
        fb->b[i].stride = w*4;
        fb->b[i].px = calloc(h, w*4);
        assert(fb->b[i].px);
    }
    return 0;
}
int lmfb_flip(lmfb_t *fb) { fb->cur ^= 1; return 0; }
void lmfb_close(lmfb_t *fb) { for (int i=0; i<2; ++i) free(fb->b[i].px); }
int lm_show(const int *layers, int n)
{
    FILE *f = fopen("layers","a");
    assert(f && n == 1 && access("camera", F_OK) != 0);
    fprintf(f, "%d\n", layers[0]);
    fclose(f);
    return 0;
}
