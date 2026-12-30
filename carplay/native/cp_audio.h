/* One nonblocking endpoint per Audi helper. All control happens on the
 * viewer thread. No samples or helper output go to the SD card. */
#ifdef CP_IOM
#include "cp_speaker.h"
#endif
struct cp_audio {
    pid_t pid;
    int fd;
    uint64_t retry, last;
};
static struct cp_audio speaker = {0,-1}, microphone = {0,-1};
static int wired_audio;

static void audio_stop(struct cp_audio *a)
{
    if (a->fd >= 0) close(a->fd);
    a->fd = -1;
    if (a->pid > 0) {
        int status, i;
        kill(a->pid, SIGTERM);
        for (i=0; i<10; i++) {
            pid_t r = waitpid(a->pid, &status, WNOHANG);
            if (r == a->pid || (r < 0 && errno == ECHILD)) break;
            usleep(5000);
        }
        if (i == 10) {
            kill(a->pid, SIGKILL);
            while (waitpid(a->pid, &status, 0) < 0 && errno == EINTR) {}
        }
    }
#ifdef CP_IOM
    /* A wedged player may have required SIGKILL before it could unlink. */
    if (a == &speaker && a->pid > 0) unlink("carplay.wav");
#endif
    a->pid = 0;
}

static int audio_start(struct cp_audio *a, int capture)
{
    int f[2], parent, child;
    char *args[] = {capture ? "./aa-mic" : "./aa-sound", "-g", capture ? "100" : "65", NULL};
#ifdef CP_IOM
    if (!capture) {
        args[0] = viewer_path;
        args[1] = "--speaker";
        args[2] = NULL;
    }
#endif
    if (a->pid > 0) return 0;
    if (pipe(f)) return -1;
    parent = f[capture ? 0 : 1];
    child = f[capture ? 1 : 0];
    if (fcntl(parent,F_SETFL,O_NONBLOCK) || fcntl(parent,F_SETFD,FD_CLOEXEC)) goto failed;
#ifdef __QNXNTO__
    {
        int map[3] = {capture ? 0 : child, capture ? child : 2, 2};
        struct inheritance h;
        memset(&h,0,sizeof h);
        a->pid = spawn(args[0],3,map,&h,args,environ);
    }
#else
    a->pid = fork();
    if (!a->pid) {
        if (dup2(child,capture ? 1 : 0) < 0) _exit(126);
        close(child);
        execv(args[0],args);
        _exit(127);
    }
#endif
    if (a->pid <= 0) goto failed;
    close(child);
    a->fd = parent;
    milestone(capture ? "Microphone helper started" : "Audio helper started");
    return 0;
failed:
    close(parent);
    close(child);
    milestone("Audio helper launch failed");
    return -1;
}

static void play_audio(const unsigned char *buf, size_t len, uint64_t now)
{
    if (now < speaker.retry) return;
    if (!audio_start(&speaker,0)) {
        ssize_t sent = write(speaker.fd,buf,len);
        speaker.last = now;
        if (sent == (ssize_t)len) return;
        if (sent >= 0 || errno == EAGAIN || errno == EINTR) {
            static int warned;
            if (!warned++) milestone("PCM pipe full or short write");
            return;
        }
        milestone("Audio output unavailable");
        audio_stop(&speaker);
    }
    speaker.retry = now + 5000000ULL;
}
