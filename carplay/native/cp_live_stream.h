#include "cp_sbc.h"

static struct live_sbc stream;
static pthread_mutex_t stream_lock = PTHREAD_MUTEX_INITIALIZER;
static int stream_done, stream_dry;
static uint64_t stream_progress;

#ifdef CP_SBC_TEST
static int sbc_attach(const char *path);
#else
#include "cp_live_qnx.h"
#endif

/* Called once with the first audible buffer. A separate path leaves the
 * regular file player available if live playback is refused by this MMI. */
static int stream_play(unsigned char *initial, unsigned used)
{
    char path[512], url[520];
    int player, active = 0, announced = 0, failed = 0;
    unsigned have = 0;
    unsigned char pcm[4096];
    uint64_t started;
    if (!getcwd(path,sizeof path) || strlen(path)+16 >= sizeof path) return -1;
    strcat(path,"/live.sbc");
    snprintf(url,sizeof url,"sbc:%s",path);
    sbc_reset(&stream.codec);
    if (stream_add(&stream,initial,used) != (int)used) return -1;
    if (sbc_attach(path)) { milestone("SBC attach failed"); return -1; }
    player = iom_open("mmi_carplay");
    if (player < 0) { milestone("SBC player failed"); return -1; }
    if (iom_output(player,"mixer:DSPOUT_TDM1_20_SAD?delay=130") < 0) {
        milestone("SBC output failed"); failed = 1;
    } else if (iom_input(player,url,1) < 0) {
        milestone("SBC input failed"); failed = 1;
    } else if (iom_play(player) < 0) {
        milestone("SBC play failed"); failed = 1;
    }
    else { active = 1; milestone("SBC stream opened"); }
    started = aa_mono_us();
    while (!failed && !stopping) {
        int added, dry;
        unsigned consumed;
        uint64_t progress, now;
        if (have < sizeof pcm) {
            ssize_t n = read(0,pcm+have,sizeof pcm-have);
            if (n > 0) have += n;
            else if (!n || (errno != EAGAIN && errno != EINTR)) break;
        }
        pthread_mutex_lock(&stream_lock);
        added = stream_add(&stream,pcm,have);
        dry = stream_dry;
        if (dry == 1) stream_dry = 2;
        consumed = stream.consumed;
        progress = stream_progress;
        pthread_mutex_unlock(&stream_lock);
        if (dry == 1) milestone("SBC buffer ran dry");
        if (added < 0) { failed = 1; break; }
        have -= added;
        if (added && have) memmove(pcm,pcm+added,have);
        now = aa_mono_us();
        if (!announced && consumed > SBC_SECOND) {
            milestone("SBC stream past one second");
            announced = 1;
        }
        if (progress < started) progress = started;
        if (now-progress > 1600000) {
            milestone("SBC stream stalled");
            failed = 1;
            break;
        }
        if (!added) usleep(4000);
    }
    pthread_mutex_lock(&stream_lock);
    stream_done = 1;
    pthread_mutex_unlock(&stream_lock);
    if (active) { iom_stop(player); iom_input_off(player); }
    close(player);
    /* Never replay the start of a song after a midstream stall. */
    if (failed && announced) return 1;
    return failed ? -1 : 0;
}
