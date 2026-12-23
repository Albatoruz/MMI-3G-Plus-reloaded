/* aa-mic [-v VOICE, 0 = 5 and 6 together] [-g GAIN%] : the car's microphone as 16 kHz mono S16LE on the output (aa-hu --mic-cmd), as long as somebody reads it.
 * aa-mic -i           what the input can do; opens nothing
 * aa-mic -l SECONDS   loudness of every voice of the input, once a second. Nothing of the sound is kept.
 * Input: card 0 device 0 "MicINRefBTNad", 8 voices; measured in the car (2026-12-23): only 5 and 6 carry sound, 5 is louder from the passenger seat; Audi's voice control takes 6. */
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/asoundlib.h>
#include "micrate.h"
static snd_pcm_t *h; static volatile sig_atomic_t quit; static int over;
static void on_term(int s) { quit = 1; alarm(2); }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static int say(const char *w, int e) { fprintf(stderr, "microphone: %s: %s\n", w, snd_strerror(e)); return 1; }
static int get(void *d, int n)
{
    int tries;
    for (tries = 0; tries < 3; tries++) {
        snd_pcm_channel_status_t s; int r = snd_pcm_plugin_read(h, d, n);
        if (r > 0) return r;
        memset(&s, 0, sizeof s); s.channel = SND_PCM_CHANNEL_CAPTURE;
        if (snd_pcm_plugin_status(h, &s) < 0) return -1;
        if (s.status != SND_PCM_STATUS_OVERRUN && s.status != SND_PCM_STATUS_READY) return -1;
        over++; if (snd_pcm_plugin_prepare(h, SND_PCM_CHANNEL_CAPTURE) < 0) return -1;
    }
    return -1;
}
int main(int c, char **v)
{
    static short in[16384], out[4096], one[4096]; int i, k, e, voice = 0, gain = 100, info = 0, rate, voices, frag; double secs = 0, t0, t1; long frames = 0;
    snd_ctl_t *ctl; snd_pcm_channel_info_t ci; snd_pcm_channel_params_t p; snd_pcm_channel_setup_t su; mrate_t mr;
    for (i = 1; i < c; i++) {
        if (!strcmp(v[i], "-i")) info = 1; else if (!strcmp(v[i], "-l") && i + 1 < c) secs = atof(v[++i]);
        else if (!strcmp(v[i], "-v") && i + 1 < c) voice = atoi(v[++i]); else if (!strcmp(v[i], "-g") && i + 1 < c) gain = atoi(v[++i]); else return 2;
    }
    signal(SIGTERM, on_term); signal(SIGHUP, on_term); signal(SIGPIPE, SIG_IGN);
    if ((e = snd_ctl_open(&ctl, 0)) < 0) return say("sound card", e);
    memset(&ci, 0, sizeof ci); ci.channel = SND_PCM_CHANNEL_CAPTURE;
    e = snd_ctl_pcm_channel_info(ctl, 0, SND_PCM_CHANNEL_CAPTURE, 0, &ci); snd_ctl_close(ctl);
    if (e < 0) return say("input", e);
    if (info || secs > 0) fprintf(stderr, "input '%s' flags %x formats %x rates %x (%d..%d) voices %d..%d fragment %d..%d align %d\n", (char *)ci.subname, ci.flags, ci.formats, ci.rates,
        ci.min_rate, ci.max_rate, ci.min_voices, ci.max_voices, ci.min_fragment_size, ci.max_fragment_size, ci.fragment_align);
    if (info) return 0;
    rate = ci.max_rate > 0 ? ci.max_rate : 11025; voices = ci.max_voices > 0 && ci.max_voices <= 8 ? ci.max_voices : 8;
    if ((e = snd_pcm_open(&h, 0, 0, SND_PCM_OPEN_CAPTURE | SND_PCM_OPEN_NONBLOCK)) < 0) return say("not free", e);
    snd_pcm_nonblock_mode(h, 0);
    memset(&p, 0, sizeof p); p.channel = SND_PCM_CHANNEL_CAPTURE; p.mode = SND_PCM_MODE_BLOCK; p.start_mode = SND_PCM_START_DATA; p.stop_mode = SND_PCM_STOP_STOP;
    p.buf.block.frag_size = 128 * 2 * voices * (rate > 30000 ? 4 : 1); p.buf.block.frags_min = 1; p.buf.block.frags_max = 16;
    p.format.interleave = 1; p.format.format = SND_PCM_SFMT_S16_LE; p.format.rate = rate; p.format.voices = voices;
    if ((e = snd_pcm_plugin_params(h, &p)) < 0) { fprintf(stderr, "code %d (10 = somebody else has the input) ", (int)p.why_failed); return say("refused", e); }
    memset(&su, 0, sizeof su); su.channel = SND_PCM_CHANNEL_CAPTURE;
    if ((e = snd_pcm_plugin_setup(h, &su)) < 0) return say("setup", e);
    frag = su.buf.block.frag_size; if (frag <= 0 || frag > (int)sizeof in) return say("fragment", -EINVAL);
    if (su.format.rate > 0) rate = su.format.rate; if (su.format.voices > 0) voices = su.format.voices;
    if (voice < 0 || voice > voices || (!voice && voices < 6)) voice = 1;
    if ((e = snd_pcm_plugin_prepare(h, SND_PCM_CHANNEL_CAPTURE)) < 0) return say("prepare", e);
    if (secs > 0) fprintf(stderr, "opened: %d Hz, %d voices, fragment %d bytes\n", rate, voices, frag);
    t0 = t1 = now(); mr_init(&mr, rate);
    if (secs > 0) {
        double sq[8]; int pk[8]; long n = 0; memset(sq, 0, sizeof sq); memset(pk, 0, sizeof pk); alarm((unsigned)secs + 5);
        while (!quit && now() - t0 < secs) {
            int r = get(in, frag); if (r <= 0) return say("read", -errno);
            r /= 2 * voices; frames += r;
            for (i = 0; i < r; i++, n++) for (k = 0; k < voices; k++) { int s = in[i * voices + k]; sq[k] += (double)s * s; if (abs(s) > pk[k]) pk[k] = abs(s); }
            if (now() - t1 >= 1) {
                fprintf(stderr, "%4.0f s  loudness (peak):", now() - t0); for (k = 0; k < voices; k++) fprintf(stderr, "  %d: %.0f (%d)", k + 1, sqrt(sq[k] / n), pk[k]);
                fprintf(stderr, "\n"); n = 0; memset(sq, 0, sizeof sq); memset(pk, 0, sizeof pk); t1 = now();
            }
        }
        fprintf(stderr, "input gives %.0f samples/s, overrun %d times\n", frames / (now() - t0), over);
    } else while (!quit) {
        int r = get(in, frag), n, at; if (r <= 0) { say("read", -errno); break; }
        r /= 2 * voices; for (i = 0; i < r; i++) { const short *s = in + i * voices; int x = voice ? s[voice - 1] : s[4] + s[5]; one[i] = (short)(x > 32767 ? 32767 : x < -32768 ? -32768 : x); }
        n = mr_run(&mr, one, r, out, gain * 256 / 100) * 2;
        for (at = 0; at < n; ) { int w = write(1, (char *)out + at, n - at); if (w <= 0) { quit = 1; break; } at += w; }
    }
    snd_pcm_plugin_flush(h, SND_PCM_CHANNEL_CAPTURE); snd_pcm_close(h); return 0;
}
