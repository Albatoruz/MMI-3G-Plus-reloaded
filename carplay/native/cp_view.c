/* One wired session, independent of App connect and its Java hooks.
 * SD removal, MENU, camera activity or a lost input reader end this process. */
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include "camwatch.h"
#include "fbscreen.h"
#include "projection.h"
#ifdef AMI_AVC
#include "ami_avc.h"
#endif

static volatile sig_atomic_t stopping;
static void stop_requested(int sig) { (void)sig; stopping = 1; }

uint64_t aa_mono_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static void milestone(const char *event)
{
    const char *path = getenv("MMI_CP_TRACE");
    if (!path) return;
    FILE *log = fopen(path, "a");
    if (log) {
        fprintf(log, "%s\n", event);
        fclose(log);
    }
}

static void report(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    if (!strncmp(fmt,"AVC ",4) || !strncmp(fmt,"Display mode ",13)) {
        char line[128];
        vsnprintf(line,sizeof line,fmt,ap);
        milestone(line);
        fputs(line,stderr);
    } else vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

/* Read-only ch8. Never wait for video or USB in the IPC reader. Byte layout
 * documented by rivit98/audi-MMI-tools, src/common/buttons/README.md. */
static pthread_mutex_t input_mutex = PTHREAD_MUTEX_INITIALIZER;
static const char *keys[32];
static unsigned head, tail;
enum { EXIT_MENU = 1, EXIT_SOURCE, EXIT_READER };
static int quit, projecting, wired_keys;
static void enqueue(const char *key)
{
    /* A burst of wheel reports must leave room to release Select, Home
     * and BACK. Each is enqueued once per physical transition. */
    unsigned limit = wired_keys && !strchr(key, '-') ? 29 : 32;
    if (tail - head < limit) keys[tail++ % 32] = key;
}

static void controls(const unsigned char *b, int n)
{
    static unsigned held, nav, source_keys;
    unsigned press, released;
    int steps;
    if (n != 27 || b[14] != 1) return;
    pthread_mutex_lock(&input_mutex);
    press = b[1] & ~held;
    released = held & ~b[1];
    held = b[1];
    if (b[3] & 4) quit = EXIT_MENU;
    else if (!projecting && (b[0] & 0x5b)) quit = EXIT_SOURCE;
    else if (projecting && (b[0] & ~source_keys & 0x4b) && !b[1] && !b[6] && !b[7])
        quit = EXIT_SOURCE;
    source_keys = b[0];
    if (projecting) {
        if ((b[0] & 0x10) && !nav) enqueue("nav\n");
        nav = b[0] & 0x10;
        /* Preserve physical press duration for the CarPlay HID knob. */
        if (wired_keys) {
            if (released & 128) enqueue("ok-\n");
            if (released & 64) enqueue("back-\n");
            if (released & 2) enqueue("home-\n");
        }
        if (press & 2) enqueue(wired_keys ? "home+\n" : "home\n");
        if (press & 1) enqueue("next\n");
        if (press & 8) enqueue("prev\n");
        if (press & 4) enqueue("play\n");
    }
    steps = (int)b[6] - b[7];
    if (steps >= -16 && steps <= 16) {
        while (steps > 0) { enqueue("right\n"); --steps; }
        while (steps < 0) { enqueue("left\n"); ++steps; }
    }
    if (press & 128) enqueue(wired_keys ? "ok+\n" : "ok\n");
    if (press & 64) enqueue(wired_keys ? "back+\n" : "back\n");
    pthread_mutex_unlock(&input_mutex);
}

static void *reader(void *arg)
{
    int fd = *(int *)arg;
    unsigned char b[1024];
    for (;;) {
        int n = read(fd, b, sizeof b);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        controls(b, n);
    }
    close(fd);
    pthread_mutex_lock(&input_mutex);
    if (!quit) quit = EXIT_READER;
    pthread_mutex_unlock(&input_mutex);
    return NULL;
}

#include "launch_key.h"
#include "fs0_menu.h"
#include "fs0_copy.h"
#include "cp_audio.h"

/* Optional PCM pipes belong to the external audio focus manager.
 * Never block camera/input processing on microphone or playback. */
static int sink = -1, source = -1;
static int media_fd(const char *text)
{
    char *end;
    long fd = strtol(text, &end, 10);
    if (*end || fd < 3 || fd > 65535 || fcntl(fd, F_GETFD)<0) return -1;
    return (int)fd;
}

static int session(struct projection *p, const char *marker, cam_t *cam)
{
    int video = 0, visible = 0, capturing = 0;
    int ami = getenv("MMI_AMI_VIEW") != NULL, page = 18;
    uint64_t first_picture_limit = ami ? 330000000ULL : 150000000ULL;
    uint64_t failure_until = 0;
    unsigned elapsed = 0, observed = 0;
    const char *pending = NULL;
    static const unsigned seconds[] = {15, 30, 60, 120, 240};
    static const char *waits[] = {"Connecting 15s", "Connecting 30s", "Connecting 60s",
                                  "Connecting 120s", "Connecting 240s"};
#ifdef AMI_AVC
    uint64_t video_start = 0, refresh = 0;
    int damaged = 0;
#endif
    unsigned char block[258] = {'M','\n'};
    size_t have = 2;
    uint64_t start = aa_mono_us(), check = 0;
    while (!stopping) {
        const char *key = NULL;
        int kind, done;
        size_t len;
        uint64_t now = aa_mono_us();
        if (cam_poll(cam, (long)((now-start)/1000), 0) < 0 || cam->up) {
            /* The camera owns the display. Never force the menu above it. */
            fbs_cover(1);
            milestone("Exit camera");
            report("Camera active or monitor unavailable");
            return 0;
        }
        if (now >= check) {
            check = now + 250000;
            if (access(marker, F_OK) != 0) return 0;
            if (ami && !video && !failure_until) {
                if (elapsed < sizeof seconds / sizeof seconds[0] &&
                    now-start >= seconds[elapsed]*1000000ULL)
                    milestone(waits[elapsed++]);
                FILE *f = fopen("ami.page", "rb");
                if (f) {
                    int next = fgetc(f);
                    fclose(f);
                    if (next != page && (next == 18 || (next >= 31 && next <= 39))) {
                        if (fbs_page(next)) return 1;
                        if (next == 33 && first_picture_limit < now-start+90000000ULL)
                            first_picture_limit = now-start+90000000ULL;
                        page = next;
                    }
                }
            }
        }
        if (now-start >= 600000000ULL || (!fbs_ready() && now-start >= first_picture_limit))
        {
            milestone("Session timeout");
            return 0;
        }
        pthread_mutex_lock(&input_mutex);
        done = quit;
        if (pending) key = pending;
        else if (head != tail) key = keys[head++ % 32];
        pthread_mutex_unlock(&input_mutex);
        int rescued = fbs_rescued();
        if (done || rescued || (!visible && key && (!strcmp(key, "back\n") || !strcmp(key, "back+\n")))) {
            milestone(done == EXIT_MENU ? "Exit MENU" :
                      done == EXIT_SOURCE ? "Exit source key" :
                      done == EXIT_READER ? "Exit input closed" :
                      rescued ? "Exit display watchdog" : "Exit BACK before picture");
            return 0;
        }
        fbs_tick();
        if (failure_until) {
            if (now >= failure_until || key) return 1;
            usleep(20000);
            continue;
        }
        if (key && visible) {
            unsigned bit = !strcmp(key,"right\n") || !strcmp(key,"left\n") ? 1 :
                           !strcmp(key,"ok+\n") ? 2 : 4;
            if (!(observed & bit)) {
                observed |= bit;
                milestone(bit == 1 ? "Wheel detected" : bit == 2 ? "Select detected" : "Key detected");
            }
            /* A full receiver pipe can otherwise drop a button release.
             * Keep the command in order and retry on the next display tick. */
            size_t bytes = strlen(key);
            ssize_t sent = write(p->input, key, bytes);
            if (sent < 0 && (errno == EAGAIN || errno == EINTR)) pending = key;
            else if (sent == (ssize_t)bytes) pending = NULL;
            else {
                milestone("Control pipe closed");
                return 1;
            }
        }
#ifdef AMI_AVC
        if (ami && video && !visible && now-video_start >= 25000000ULL) {
            milestone("No decoded picture within 25s of video headers");
            if (fbs_page(39)) return 1;
            failure_until = now + 8000000ULL;
            continue;
        }
        if (ami && video && (!visible || damaged) && now >= refresh) {
            if (projection_send(p,"refresh\n",8)) return 1;
            damaged = 0;
            refresh = now + 5000000ULL;
            milestone("Requested video key frame");
        }
#endif
        if (fbs_want_key() && projection_send(p, "refresh\n", 8)) return 1;
        if (speaker.pid > 0 && now - speaker.last > 2500000ULL) audio_stop(&speaker);
        if (capturing) {
            ssize_t n = read(source, block+have, sizeof block-have);
            if (n>0) have+=n;
            else if (!n || (errno!=EAGAIN && errno!=EINTR)) {
                capturing=0;
                if (wired_audio) {
                    audio_stop(&microphone);
                    source=-1;
                    milestone("Microphone unavailable");
                }
            }
            if (have==sizeof block) {
                if (projection_send(p,block,have)) return 1;
                have=2;
            }
        }
        kind = projection_read(p, &len);
        if (ami && !visible && (kind < 0 || kind == 'E')) {
            milestone("Wired session ended before first picture");
            if (fbs_page(39)) return 1;
            failure_until = now + 8000000ULL;
            continue;
        }
        if (kind < 0) { milestone("Receiver pipe closed or invalid"); return 1; }
        if (kind == 'H' || kind == 'E') {
            milestone(kind == 'H' ? "Phone requested Audi" : "iAP2 link closed");
            return 0;
        }
        if (kind == 'M' || kind == 'm') {
            if (wired_audio) {
                if (kind == 'M') audio_start(&microphone,1);
                else audio_stop(&microphone);
                source = microphone.fd;
            }
            capturing = kind == 'M' && source>=0;
            have=2;
        }
        if (kind == 'A' && wired_audio) play_audio(p->buf+4,len,now);
        if (kind == 'A' && sink>=0) {
            ssize_t sent=write(sink,p->buf+4,len);
            if (sent<0 && errno!=EAGAIN && errno!=EINTR) sink=-1;
        }
        if (kind == 'V') {
            if (!video) {
                video = 1;
#ifdef AMI_AVC
                video_start = now;
                refresh = now + 2000000ULL;
#endif
            }
#ifdef AMI_AVC
            if (ami) {
                if (ami_avc_push(p->buf + 4,(int)len)) damaged = 1;
            }
            else
#endif
                fbs_push(p->buf + 4, (int)len);
            if (!visible && fbs_ready()) {
                milestone("First frame decoded");
                visible = 1;
            }
        }
        if (!kind) usleep(ami && !video ? 20000 : 4000);
    }
    return 0;
}

int main(int argc, char **argv)
{
    static int fd;
    struct projection p;
    pthread_t tid;
    cam_t cam = {0};
    int rc = 1;
    const char *args[] = {"./mmi-wired", "MFI", "state", "silent", NULL};
    report("If you bought this software, you have been scammed. It is non-commercial and free for everyone.");
#ifdef CP_IOM
    if (argc == 2 && !strcmp(argv[1], "--speaker")) return cp_speaker();
    viewer_path = argv[0];
#endif
    if (argc == 2 && !strcmp(argv[1], "--wait-back")) return wait_for_back();
    if (argc == 2 && !strcmp(argv[1], "--copy-fs0")) return copy_flash();
    int h4 = (argc==6 || argc==8) && !strcmp(argv[2],"--h4");
    int controller=-1;
    const char *wireless[] = {"./mmi-wlan", "MFI", "state", h4 ? argv[3] : NULL,
                              "3", "H4", h4 ? argv[4] : NULL, NULL};
    unsetenv("MMI_CP_MIC");
    if (h4) {
        controller=media_fd(argv[5]);
        if (controller<0 || !strcmp(argv[1],"fs0-pages.bin")) return 1;
        if (argc==8) {
            sink=media_fd(argv[6]); source=media_fd(argv[7]);
            if (sink<0 || source<0 || sink==source || source==controller || sink==controller) return 1;
            int pair[2]={sink,source};
            for (int i=0;i<2;++i) {
                int flags=fcntl(pair[i],F_GETFL);
                if (flags<0 || !(flags&O_NONBLOCK) || fcntl(pair[i],F_SETFD,FD_CLOEXEC)) return 1;
            }
            if (setenv("MMI_CP_MIC","1",1)) return 1;
        }
        if (getenv("MMI_DISK_RECEIVER")) wireless[0]="/mnt/mediadisk/mmi-carplay/mmi-wlan";
    }
    if ((!h4 && argc != 2) || access(argv[1], F_OK) || cam_open() || cam_poll(&cam, 0, 0) < 0 || cam.up)
        return 1;
    if (!strcmp(argv[1], "fs0-pages.bin")) { fbs_decoder(0); fbs_boost(0); }
    fbs_boost(0);
    milestone("Opening display");
    if (fbs_open(report)) { milestone("Display open failed"); return 1; }
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, stop_requested);
    signal(SIGINT, stop_requested);
    signal(SIGHUP, stop_requested);
    if (!strcmp(argv[1], "fs0-pages.bin")) {
        char *sd = getenv("MMI_BACKUP_SD");
        fbs_pages(argv[1]);
        fd = open("/dev/ipc/ch8", O_RDONLY | O_CLOEXEC);
        if (sd && *sd == '/' && fd >= 0 && !pthread_create(&tid, NULL, reader, &fd)) {
            pthread_detach(tid);
            rc = backup_menu(&cam, sd);
        }
        fbs_close();
        return rc;
    }
    if (!h4 && !access("wait.bin", F_OK)) {
        fbs_pages("wait.bin");
        if (cam_poll(&cam, 0, 0) < 0 || cam.up || fbs_page(18)) {
            milestone("Waiting screen unavailable");
            fbs_close();
            return 1;
        }
        milestone("Waiting screen shown");
    }
    if (getenv("MMI_DISK_RECEIVER")) args[0] = "/mnt/mediadisk/mmi-carplay/mmi-wired";
    projecting = !h4;
    wired_keys = projecting && getenv("MMI_AMI_VIEW");
    wired_audio = wired_keys;
#ifndef CP_IOM
    wired_audio = wired_audio && !access("./aa-sound",X_OK);
#endif
    if (wired_audio && !access("./aa-mic",X_OK)) args[3]="mic";
    if (projection_start_fd(&p, h4 ? wireless : args, controller)) { fbs_close(); return 1; }
    /* Only open the input channel after spawn. No child inherits the reader. */
    fd = open("/dev/ipc/ch8", O_RDONLY | O_CLOEXEC);
    if (fd >= 0 && !pthread_create(&tid, NULL, reader, &fd)) {
        pthread_detach(tid);
        fbs_session();
#ifdef AMI_AVC
        if (getenv("MMI_AMI_VIEW")) ami_avc_open(milestone);
#endif
        rc = session(&p, argv[1], &cam);
        milestone(stopping ? "Viewer signalled" : rc ? "Viewer error" : "Viewer returned");
#ifdef AMI_AVC
        if (getenv("MMI_AMI_VIEW")) ami_avc_close();
#endif
    } else {
        if (fd >= 0) close(fd);
        milestone("No input reader");
        report("No input reader");
    }
    fbs_close();
    audio_stop(&microphone);
    audio_stop(&speaker);
    projection_stop(&p);
    return rc;
}
