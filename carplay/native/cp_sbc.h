/* Audi's sbc: source expects a 44.1 kHz stereo stream. Duplicate the
 * receiver's mono channel at half gain. Keep interpolation phase across
 * arbitrary pipe boundaries and never expose partial encoded frames. */
#include <sbc.h>
#define PCM_LEAD 6400u
#define SBC_BYTES 120u
#define SBC_SECOND (44100u*SBC_BYTES/128u)
#define SBC_TOTAL (600u*44100u/128u*SBC_BYTES)
#define SBC_HISTORY 65536u
struct live_sbc {
    sbc_t codec;
    int16_t samples[128];
    int previous;
    unsigned phase, count, end, consumed;
    unsigned char data[SBC_HISTORY];
};

static int encode_block(struct live_sbc *w)
{
    static const struct sbc_frame format = {
        false, SBC_FREQ_44K1, SBC_MODE_STEREO, SBC_BAM_LOUDNESS, 16, 8, 54
    };
    uint32_t frame[SBC_BYTES/4];
    unsigned i;
    if (sbc_get_frame_size(&format) != sizeof frame ||
        sbc_encode(&w->codec,w->samples,1,w->samples,1,&format,frame,sizeof frame)) return -1;
    for (i=0; i<SBC_BYTES; ++i)
        w->data[w->end++ % SBC_HISTORY] = ((unsigned char *)frame)[i];
    w->count = 0;
    return 0;
}

static int stream_add(struct live_sbc *w,const unsigned char *p,unsigned n)
{
    unsigned i;
    for (i=0; i+1<n && w->end-w->consumed < SBC_SECOND/3; i+=2) {
        int sample = (int16_t)(p[i] | p[i+1]<<8) / 2;
        while (w->phase < 441) {
            w->samples[w->count++] = w->previous + (sample-w->previous)*(int)w->phase/441;
            w->phase += 160;
            if (w->count==128 && encode_block(w)) return -1;
        }
        w->phase -= 441;
        w->previous = sample;
    }
    return i;
}

static int stream_read(struct live_sbc *w,unsigned off,unsigned char *dst,unsigned n)
{
    unsigned first;
    if (!n || off >= SBC_TOTAL) return 0;
    if (off > w->end || off + SBC_HISTORY < w->end) return -2;
    if (off == w->end) return -1;
    if (n > w->end-off) n = w->end-off;
    first = SBC_HISTORY - off % SBC_HISTORY;
    if (first > n) first = n;
    memcpy(dst,w->data+off%SBC_HISTORY,first);
    memcpy(dst+first,w->data,n-first);
    if (off+n > w->consumed) w->consumed = off+n;
    return n;
}
