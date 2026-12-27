/* aa-sound [-r RATE] [-g GAIN%] [-d DEVICE] [-t SECONDS HZ]: 16 kHz mono S16LE from the input to one of the MMI's sound outputs.
 * Device 1 is "navi", the output of Audi's own prompts. While the input is late, silence is played: the output never runs dry.
 * -t: no input, a test tone (0 Hz = silence) and how long the output really took for it = its true rate. */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>
#include <sys/asoundlib.h>
#include <pthread.h>
#include <sched.h>
#include "sndrate.h"
#include "sndjit.h"
#define FRAG 1024                        /* bytes: 11.6 ms at 44.1 kHz */
#define FRAGS 16                         /* 0.19 s in the output (was 0.12 s: about every second prompt ran dry once or more, logs 2026-12-25/26) */
#define PRIO 17                          /* above Audi's and our busy picture work: the voice takes little time but must never wait long */
static snd_pcm_t *h; static volatile sig_atomic_t quit; static int under; static long wrote;
static void on_term(int s) { quit = 1; alarm(2); }          /* stuck in the driver: SIGALRM ends us */
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static int say(const char *w, int e) { printf("%s: %s", w, snd_strerror(e)); fflush(stdout); return 1; }
static int put(const void *d, int n)          /* one fragment; a dry output is started again */
{
    int tries;
    for (tries = 0; tries < 3; tries++) {
        snd_pcm_channel_status_t s; int r = snd_pcm_plugin_write(h, d, n);
        if (r == n) { wrote += n; return 0; }
        memset(&s, 0, sizeof s); s.channel = SND_PCM_CHANNEL_PLAYBACK;
        if (snd_pcm_plugin_status(h, &s) < 0) return -1;
        if (s.status != SND_PCM_STATUS_UNDERRUN && s.status != SND_PCM_STATUS_READY) return -1;
        under++; if (snd_pcm_plugin_prepare(h, SND_PCM_CHANNEL_PLAYBACK) < 0) return -1;
    }
    return -1;
}
int main(int c, char **v)
{
    static short in[640], out[8192]; short acc[FRAG / 2]; int fillf = 0, e, i, rate = 44100, gain = 100, dev = 1, hz = 0, eof = 0; double secs = 0, t0;
    snd_pcm_channel_params_t p; srate_t sr; static jit_t jit; long real = 0;
    for (i = 1; i < c; i++) {
        if (!strcmp(v[i], "-r") && i + 1 < c) rate = atoi(v[++i]); else if (!strcmp(v[i], "-g") && i + 1 < c) gain = atoi(v[++i]);
        else if (!strcmp(v[i], "-d") && i + 1 < c) dev = atoi(v[++i]); else if (!strcmp(v[i], "-t") && i + 2 < c) { secs = atof(v[++i]); hz = atoi(v[++i]); }
        else return 2;
    }
    if (rate < 16000 || rate > 96000 || gain < 0 || gain > 400) return 2;
    signal(SIGTERM, on_term); signal(SIGHUP, on_term); signal(SIGPIPE, SIG_IGN);
    {   struct sched_param sp; memset(&sp, 0, sizeof sp); sp.sched_priority = PRIO;
        if (pthread_setschedparam(pthread_self(), SCHED_RR, &sp)) { printf("priority %d refused\n", PRIO); fflush(stdout); } }
    for (i = 0; (e = snd_pcm_open(&h, 0, dev, SND_PCM_OPEN_PLAYBACK | SND_PCM_OPEN_NONBLOCK)) < 0 && e == -EBUSY && i < 15 && !quit; i++) usleep(100000);
    if (e < 0) return say("output not free", e);
    snd_pcm_nonblock_mode(h, 0);
    memset(&p, 0, sizeof p);
    p.channel = SND_PCM_CHANNEL_PLAYBACK; p.mode = SND_PCM_MODE_BLOCK; p.start_mode = SND_PCM_START_FULL; p.stop_mode = SND_PCM_STOP_STOP;
    p.buf.block.frag_size = FRAG; p.buf.block.frags_min = 1; p.buf.block.frags_max = FRAGS;
    p.format.interleave = 1; p.format.format = SND_PCM_SFMT_S16_LE; p.format.rate = 44100; p.format.voices = 1;
    /* refused although the format is right: seen in the car while Audi's prompt connection is up (2026-12-23), code 10 = somebody else has the output */
    for (i = 0; (e = snd_pcm_plugin_params(h, &p)) < 0 && i < 15 && !quit; i++) {
        if (!i) { printf("output refuses the settings: %s, code %d; trying on\n", snd_strerror(e), (int)p.why_failed); fflush(stdout); }
        p.why_failed = 0; usleep(100000);
    }
    if (e < 0) return say("output refused for 1.5 s", e);
    if (i) { printf("output accepted after %d ms\n", i * 100); fflush(stdout); }
    {   snd_pcm_channel_setup_t s; memset(&s, 0, sizeof s); s.channel = SND_PCM_CHANNEL_PLAYBACK;
        if (snd_pcm_plugin_setup(h, &s) >= 0 && s.buf.block.frag_size != FRAG) { printf("fragment %d", s.buf.block.frag_size); fflush(stdout); if (s.buf.block.frag_size > FRAG) return 1; } }
    if ((e = snd_pcm_plugin_prepare(h, SND_PCM_CHANNEL_PLAYBACK)) < 0) return say("prepare", e);
    t0 = now();
    if (secs > 0) {
        long n = (long)(secs * rate), k = 0; double tf = 0; long kf = 0;
        while (k < n && !quit) {
            for (i = 0; i < FRAG / 2; i++, k++) { double env = k < rate / 50 ? k / (rate / 50.0) : 1; acc[i] = (short)(hz ? 6000 * env * sin(6.283185307 * hz * k / rate) : 0); }
            if (put(acc, FRAG)) return say("write", -errno);
            if (!tf && k > FRAGS * FRAG) { tf = now(); kf = k; }        /* from here on every write waits for the output */
        }
        printf("output takes %.0f samples/s, ran dry %d times", tf ? (k - kf) / (now() - tf) : 0.0, under); fflush(stdout);
    } else {
        printf("ready\n"); fflush(stdout);         /* the output is ours (sound.c waits for this) */
        sr_init(&sr, 16000, rate);
        jit_init(&jit, now());
        while (!quit) {
            fd_set f; struct timeval tv; int n;
            FD_ZERO(&f); FD_SET(0, &f); tv.tv_sec = 0; tv.tv_usec = jit.hold || jit.n < 2 ? 8000 : 0;
            if (!eof && jit_room(&jit) >= 1280 && select(1, &f, 0, 0, &tv) > 0) {
                int r = read(0, jit.q + jit.n, 1280);
                if (r <= 0) eof = 1; else { jit.n += r; real += r; }
            }
            n = jit_take(&jit, in, eof, now());
            if (n == -1) continue;
            if (n == -2) { if (!fillf) break; memset(acc + fillf, 0, (FRAG / 2 - fillf) * 2); fillf = 0; if (put(acc, FRAG)) break; continue; }
            if (!n) { n = 128; memset(in, 0, n * 2); }                  /* collecting: 8 ms of silence */
            n = sr_run(&sr, in, n, out, gain * 256 / 100);
            for (i = 0; i < n; ) { int k = FRAG / 2 - fillf; if (k > n - i) k = n - i; memcpy(acc + fillf, out + i, k * 2); fillf += k; i += k; if (fillf == FRAG / 2) { fillf = 0; if (put(acc, FRAG)) { quit = 2; break; } } }
        }
        printf("%.1f s played in %.1f s, %d pauses, ran dry %d times%s", real / 32000.0, now() - t0, jit.gaps, under, quit == 2 ? ", write failed" : quit ? ", stopped" : ""); fflush(stdout);
    }
    if (!quit) {                          /* the driver's own "drain" fails now and then: push the rest out with silence */
        memset(acc, 0, sizeof acc);
        for (i = 0; i <= FRAGS && !quit; i++) if (put(acc, FRAG)) break;
    }
    snd_pcm_plugin_flush(h, SND_PCM_CHANNEL_PLAYBACK);
    snd_pcm_close(h);
    return quit == 2;
}
