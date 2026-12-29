#include "cp_live_wave.h"

static struct live_wave stream;
static pthread_mutex_t stream_lock = PTHREAD_MUTEX_INITIALIZER;
static int wave_done;
static uint64_t wave_progress;

#ifdef CP_WAVE_TEST
static int wave_attach(const char *path);
#else
#include "cp_live_qnx.h"
#endif

/* Called once with the first audible buffer. A separate path leaves the
 * regular file player available if live playback is refused by this MMI. */
static int stream_play(unsigned char *initial, unsigned used)
{
    char path[512];
    int player, active = 0, announced = 0, failed = 0;
    unsigned have = 0;
    unsigned char pcm[4096];
    uint64_t started;
    if (!getcwd(path,sizeof path) || strlen(path)+16 >= sizeof path) return -1;
    strcat(path,"/live.wav");
    wave_init(&stream);
    if (wave_add(&stream,initial,used) != used || wave_attach(path)) return -1;
    player = iom_open("mmi_carplay");
    if (player < 0) return -1;
    if (iom_output(player,"mixer:DSPOUT_TDM1_20_SAD") < 0 ||
        iom_input(player,path,1) < 0 || iom_play(player) < 0) failed = 1;
    else { active = 1; milestone("PCM stream opened"); }
    started = aa_mono_us();
    while (!failed && !stopping) {
        unsigned added, consumed;
        uint64_t progress, now;
        if (have < sizeof pcm) {
            ssize_t n = read(0,pcm+have,sizeof pcm-have);
            if (n > 0) have += n;
            else if (!n || (errno != EAGAIN && errno != EINTR)) break;
        }
        pthread_mutex_lock(&stream_lock);
        added = wave_add(&stream,pcm,have);
        consumed = stream.consumed;
        progress = wave_progress;
        pthread_mutex_unlock(&stream_lock);
        have -= added;
        if (added && have) memmove(pcm,pcm+added,have);
        now = aa_mono_us();
        if (!announced && consumed > PCM_BPS) {
            milestone("PCM stream past one second");
            announced = 1;
        }
        if (progress < started) progress = started;
        if (now-progress > 1600000) {
            milestone("PCM stream stalled");
            failed = 1;
            break;
        }
        if (!added) usleep(4000);
    }
    pthread_mutex_lock(&stream_lock);
    wave_done = 1;
    pthread_mutex_unlock(&stream_lock);
    if (active) { iom_stop(player); iom_input_off(player); }
    close(player);
    /* Never replay the start of a song after a midstream stall. */
    if (failed && announced) return 1;
    return failed ? -1 : 0;
}
