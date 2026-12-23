/* Reads /dev/slog (every open has its own position; the first read starts at the oldest line, so a camera that is already on is seen). */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/slog.h>
#include "camwatch.h"
static int fd = -1;
int cam_open(void)
{
    if (fd < 0) fd = open("/dev/slog", O_RDONLY | O_NONBLOCK);
    return fd < 0 ? -1 : 0;
}
int cam_poll(cam_t *c, long now, int verbose)
{
    static int b[4096]; char t[_SLOG_MAXSIZE + 8]; int n, i, w, k, was, turns;
    if (fd < 0) return -1;
    for (turns = 0; turns < 200; turns++) {
        n = read(fd, b, sizeof b);
        if (n < 0) return errno == EAGAIN || errno == EINTR ? 0 : -1;
        if (n == 0) return 0;
        n /= (int)sizeof b[0];
        for (i = 0; i + _SLOG_HDRINTS <= n; i += w) {
            k = _SLOG_GETCOUNT(b[i]); w = k + _SLOG_HDRINTS;
            if (i + w > n) break;
            if (!_SLOG_GETTEXT(b[i])) continue;
            memcpy(t, b + i + _SLOG_HDRINTS, k * sizeof b[0]); t[k * sizeof b[0]] = 0;
            was = c->up; cam_line(c, t, now);
            if (verbose && was != c->up) printf("camera %s\n", c->up ? "ON" : "off");
        }
    }
    return 0;
}
