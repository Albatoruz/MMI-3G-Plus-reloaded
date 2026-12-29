/* Private io-media player for the installed viewer. No App Connect Java
 * audio-focus service runs here. The receiver supplies 16 kHz mono S16LE.
 * Prefer one continuous virtual WAV. Regular clips are a fallback.
 * Only this child may wait for io-media, never the display/camera loop. */
#include "iomplay.h"
#include <sys/stat.h>
static char *viewer_path;

static void put32(unsigned char *p, unsigned v)
{
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

static void wave_header(unsigned char *hdr, unsigned n)
{
    memset(hdr,0,44);
    memcpy(hdr,"RIFF....WAVEfmt ",16);
    put32(hdr+4, n+36);
    put32(hdr+16,16);
    hdr[20] = hdr[22] = 1;
    put32(hdr+24,16000);
    put32(hdr+28,32000);
    hdr[32] = 2;
    hdr[34] = 16;
    memcpy(hdr+36,"data",4);
    put32(hdr+40,n);
}
#if defined(__QNXNTO__) || defined(CP_WAVE_TEST)
#include "cp_live_stream.h"
#endif

static int wave_write(const char *path, unsigned char *data, unsigned n)
{
    unsigned char hdr[44];
    unsigned i;
    int fd, ok;
    wave_header(hdr,n);
    for (i=0; i+1<n; i+=2) {
        int sample = (int16_t)(data[i] | data[i+1]<<8);
        uint16_t scaled = sample / 2;
        data[i] = scaled;
        data[i+1] = scaled >> 8;
    }
    fd = open(path,O_WRONLY|O_CREAT|O_EXCL,0600);
    if (fd < 0) return -1;
    ok = write(fd,hdr,sizeof hdr)==sizeof hdr && write(fd,data,n)==(ssize_t)n;
    if (close(fd) || !ok) { unlink(path); return -1; }
    return 0;
}

static void release_player(int fd, const char *path)
{
    iom_stop(fd);
    iom_input_off(fd);
    close(fd);
    unlink(path);
}

static int cp_speaker(void)
{
    static unsigned char data[32000];
    char path[512];
    int player = -1, eof = 0, announced = 0, audible = 0;
    unsigned used = 0, limit = sizeof data;
#if defined(__QNXNTO__) || defined(CP_WAVE_TEST)
    limit = PCM_LEAD;
#endif
    uint64_t last = 0, until = 0;
    if (!getcwd(path,sizeof path) || strlen(path)+16 >= sizeof path ||
        fcntl(0,F_SETFL,O_NONBLOCK)<0) return 1;
    strcat(path,"/carplay.wav");
    signal(SIGTERM,stop_requested);
    while (!stopping) {
        uint64_t now = aa_mono_us();
        if (player >= 0 && now >= until) {
            release_player(player,path);
            player = -1;
        }
        if (!eof && used < limit) {
            ssize_t n = read(0,data+used,limit-used);
            if (n > 0) {
                unsigned i;
                for (i=used; i<used+n && !audible; i++) audible = data[i]!=0;
                used += n;
                last = now;
            } else if (!n) eof = 1;
            else if (errno!=EAGAIN && errno!=EINTR) break;
        }
        if (used && (used == limit || eof || now-last >= 120000)) {
            if (!audible || used < 2) used = audible = 0;
            else if (player < 0) {
                used &= ~1u;
#if defined(__QNXNTO__) || defined(CP_WAVE_TEST)
                if (limit == PCM_LEAD) {
                    int result = stream_play(data,used);
                    if (!result) return 0;
                    if (result > 0) { used = audible = 0; limit = sizeof data; continue; }
                    milestone("PCM stream fallback");
                    limit = sizeof data;
                }
#endif
                if (wave_write(path,data,used)) { milestone("PCM staging failed"); return 1; }
                player = iom_open("mmi_carplay");
                if (player < 0 || iom_output(player,"mixer:DSPOUT_TDM1_20_SAD") < 0 ||
                    iom_input(player,path,1) < 0 || iom_play(player)<0) {
                    if (player >= 0) close(player);
                    unlink(path);
                    milestone("PCM media player failed");
                    return 1;
                }
                if (!announced) milestone("PCM media playback requested");
                announced = 1;
                until = aa_mono_us() + (uint64_t)used*1000000/32000;
                used = audible = 0;
            }
        }
        if (eof && !used && player < 0) break;
        usleep(4000);
    }
    if (player >= 0) release_player(player,path);
    return 0;
}
