/* Optional external projection source. A record is tag, 24-bit big-endian
 * length, payload. Keep partial reads across ticks so the camera, menu and
 * quit command still work during USB enumeration and trust prompts. */
#ifndef PROJECTION_H
#define PROJECTION_H
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#ifdef __QNXNTO__
#include <spawn.h>
extern char **environ;
#endif

struct projection {
    pid_t pid;
    int input, output;
    unsigned char *buf;
    size_t have, need;
};
#define PROJECTION_MAX 1048576

static int projection_start_fd(struct projection *p, const char *const *args, int controller)
{
    int in[2], out[2];
    if (pipe(in)) return -1;
    if (pipe(out)) { close(in[0]); close(in[1]); return -1; }
    p->buf = malloc(PROJECTION_MAX + 4);
    p->need = 4; p->have = 0;
    p->input = in[1]; p->output = out[0]; p->pid = -1;
    if (p->buf && !fcntl(in[1], F_SETFL, O_NONBLOCK) && !fcntl(out[0], F_SETFL, O_NONBLOCK)
        && !fcntl(in[1], F_SETFD, FD_CLOEXEC) && !fcntl(out[0], F_SETFD, FD_CLOEXEC)) {
#ifdef __QNXNTO__
        int map[4] = {in[0], out[1], 2, controller};
        struct inheritance h;
        memset(&h, 0, sizeof h);
        p->pid = spawn(args[0], controller >= 0 ? 4 : 3, map, &h, (char *const *)args, environ);
#else
        p->pid = fork();
        if (!p->pid) {
            if (dup2(in[0], 0) < 0 || dup2(out[1], 1) < 0) _exit(126);
            close(in[0]); close(out[1]);
            if (controller >= 0 && (dup2(controller, 3) < 0 || fcntl(3, F_SETFD, 0))) _exit(126);
            execv(args[0], (char *const *)args); _exit(127);
        }
#endif
    }
    close(in[0]); close(out[1]);
    if (p->pid < 0) { close(in[1]); close(out[0]); free(p->buf); return -1; }
    return 0;
}

static int projection_start(struct projection *p, const char *const *args)
{
    return projection_start_fd(p, args, -1);
}

static void projection_stop(struct projection *p)
{
    int i, status;
    close(p->input);
    for (i = 0; i < 50; i++) {
        unsigned char discard[4096];
        pid_t done = waitpid(p->pid, &status, WNOHANG);
        if (done == p->pid || (done < 0 && errno == ECHILD)) break;
        if (i == 40) kill(p->pid, SIGTERM);
        if (read(p->output, discard, sizeof discard) <= 0) usleep(20000);
    }
    if (i == 50) {
        kill(p->pid, SIGKILL);
        while (waitpid(p->pid, &status, 0) < 0 && errno == EINTR) {}
    }
    close(p->output); free(p->buf);
}

/* Short writes would desynchronise the command stream. Drop whole packets
 * when backpressured, never block the menu thread. */
static int projection_send(struct projection *p, const void *buf, size_t n)
{
    ssize_t r = write(p->input, buf, n);
    return r == (ssize_t)n || (r < 0 && (errno == EAGAIN || errno == EINTR)) ? 0 : -1;
}

static int projection_read(struct projection *p, size_t *len)
{
    unsigned char *b = p->buf;
    for (;;) {
        ssize_t r = read(p->output, b + p->have, p->need - p->have);
        if (r < 0 && (errno == EAGAIN || errno == EINTR)) return 0;
        if (r <= 0) return -1;
        p->have += r;
        if (p->have < p->need) continue;
        if (p->need == 4) {
            size_t n = (b[1] << 16) | (b[2] << 8) | b[3];
            if (n > PROJECTION_MAX || !(b[0]=='V' ? n > 0 : b[0]=='A' ? n && !(n & 1) :
                (b[0]=='H' || b[0]=='E' || b[0]=='M' || b[0]=='m') && !n)) return -1;
            p->need += n;
            if (n) continue;
        }
        *len = p->need - 4;
        p->have = 0; p->need = 4;
        return b[0];
    }
}
#endif
