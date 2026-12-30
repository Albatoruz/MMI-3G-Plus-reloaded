/* See iomplay.h. Command numbers and argument layouts read from mme-becker (K0942_4), work/ghidra/iom.c. */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>
#include "iomplay.h"

#define D_CREATED   ((int)0xc0040f00)   /* sent once right after the open, value 1 */
#define D_INPUT     ((int)0x80040f01)
#define D_INPUT_OFF 0x0f02
#define D_PLAY      0x0f06
#define D_STOP      0x0f07
#define D_TIME      0x40200f08
#define D_STATUS    0x40180f09
#define D_ERROR     0x40100f11
#define D_OUTPUT    ((int)0x80080f20)
#define D_VPROPS    ((int)0x80340fa2)   /* flags, source x1 y1 x2 y2, destination x1 y1 x2 y2, 4 spare */

static int simple(int fd, int cmd, void *buf, size_t n)
{
    int e = devctl(fd, cmd, buf, n, NULL);
    if (e != EOK) { errno = e; return -1; }
    return 0;
}

int iom_open(const char *name)
{
    char path[128];
    int fd, f, one = 1, e;
    if (snprintf(path, sizeof path, "/dev/io-media/graphs/trackplayer/%s", name) >= (int)sizeof path) { errno = ENAMETOOLONG; return -1; }
    fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0626);       /* 0x196, as mme-becker */
    if (fd < 0) return -1;
    f = fcntl(fd, F_GETFD);
    if (f < 0 || fcntl(fd, F_SETFD, f | FD_CLOEXEC) < 0 || simple(fd, D_CREATED, &one, sizeof one) < 0) {
        e = errno; close(fd); errno = e; return -1;
    }
    return fd;
}

int iom_output(int fd, const char *url)
{
    unsigned type = 1;                                     /* 1 = sound */
    int info = 0, e;
    iov_t v[2];
    SETIOV(&v[0], &type, sizeof type);
    SETIOV(&v[1], (void *)url, strlen(url) + 1);
    e = devctlv(fd, D_OUTPUT, 2, 0, v, NULL, &info);
    if (e != EOK) { errno = e; return -1; }
    return info;
}

int iom_input(int fd, const char *path, long long id)
{
    int e;
    iov_t v[2];
    SETIOV(&v[0], &id, sizeof id);
    SETIOV(&v[1], (void *)path, strlen(path) + 1);
    e = devctlv(fd, D_INPUT, 2, 0, v, NULL, NULL);
    if (e != EOK) { errno = e; return -1; }
    return 0;
}

int iom_play(int fd)      { return simple(fd, D_PLAY, NULL, 0); }
int iom_stop(int fd)      { return simple(fd, D_STOP, NULL, 0); }
int iom_input_off(int fd) { return simple(fd, D_INPUT_OFF, NULL, 0); }
int iom_status(int fd, unsigned out[6]) { return simple(fd, D_STATUS, out, 24); }
int iom_time(int fd, unsigned out[8])   { return simple(fd, D_TIME, out, 32); }
int iom_error(int fd, unsigned out[4])  { return simple(fd, D_ERROR, out, 16); }
int iom_rect(int fd, const int *src, const int *dst)
{
    int m[13]; memset(m, 0, sizeof m);
    if (!src || !dst) m[0] = 1; else { memcpy(m + 1, src, 16); memcpy(m + 5, dst, 16); }
    return simple(fd, D_VPROPS, m, sizeof m);
}
