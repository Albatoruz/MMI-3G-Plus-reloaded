/* MMI: what every sound output can do. Asks the control device only: opens no output, plays nothing. */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/asoundlib.h>
int main(void)
{
    snd_ctl_t *c; int e, d, k;
    if ((e = snd_ctl_open(&c, 0)) < 0) { printf("control: %s\n", snd_strerror(e)); return 1; }
    for (d = 0; d < 6; d++) for (k = 0; k < 2; k++) {
        snd_pcm_channel_info_t i; memset(&i, 0, sizeof i); i.channel = k ? SND_PCM_CHANNEL_CAPTURE : SND_PCM_CHANNEL_PLAYBACK;
        if (k && d) continue;
        if ((e = snd_ctl_pcm_channel_info(c, d, i.channel, 0, &i)) < 0) { printf("%d %s: %s\n", d, k ? "in" : "out", snd_strerror(e)); continue; }
        printf("%d %s '%s' flags %x formats %x rates %x (%d..%d) voices %d..%d frag %d..%d align %d buffer %d mixer %d/%d '%s'\n", d, k ? "in " : "out", (char *)i.subname, i.flags, i.formats, i.rates,
               i.min_rate, i.max_rate, i.min_voices, i.max_voices, i.min_fragment_size, i.max_fragment_size, i.fragment_align, i.max_buffer_size, i.mixer_device, (int)i.mixer_gid.index, i.mixer_gid.name);
    }
    snd_ctl_close(c); return 0;
}
