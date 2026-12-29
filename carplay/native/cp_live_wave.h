/* A seekable WAV view of live PCM. Only the speaker child owns this data.
 * The player may probe the header or tail before sequential playback.
 * Keep history for rereads, and never allocate a ten-minute file. */
#define PCM_BPS 32000u
#define WAV_BYTES (44u + 600u * PCM_BPS)
#define PCM_HISTORY 65536u
#define PCM_LEAD 6400u
struct live_wave {
    unsigned char header[44], data[PCM_HISTORY];
    unsigned end, consumed;
};
static void wave_init(struct live_wave *w)
{
    memset(w,0,sizeof *w);
    wave_header(w->header,WAV_BYTES-44);
}

/* Caller holds the stream lock. Accept only complete signed samples. */
static unsigned wave_add(struct live_wave *w, const unsigned char *p, unsigned n)
{
    unsigned i, room = PCM_LEAD - (w->end - w->consumed);
    if (n > room) n = room;
    n &= ~1u;
    for (i=0; i<n; i+=2) {
        uint16_t v = (int16_t)(p[i] | p[i+1]<<8) / 2;
        w->data[w->end++ % PCM_HISTORY] = v;
        w->data[w->end++ % PCM_HISTORY] = v >> 8;
    }
    return n;
}

/* -1 asks the reader to wait for live PCM. Tail probes must neither drain
 * the buffer nor advance the playback cursor. */
static int wave_read(struct live_wave *w, unsigned off, unsigned char *dst, unsigned n)
{
    unsigned first;
    if (off >= WAV_BYTES || !n) return 0;
    if (n > WAV_BYTES-off) n = WAV_BYTES-off;
    if (off < 44) {
        unsigned header = n > 44-off ? 44-off : n;
        memcpy(dst,w->header+off,header);
        if (n == header || !w->end) return header;
        return header + wave_read(w,44,dst+header,n-header);
    }
    off -= 44;
    if (off > w->end || off + PCM_HISTORY < w->end) {
        memset(dst,0,n);
        return n;
    }
    if (off == w->end) return -1;
    if (n > w->end-off) n = w->end-off;
    first = PCM_HISTORY - off % PCM_HISTORY;
    if (first > n) first = n;
    memcpy(dst,w->data+off%PCM_HISTORY,first);
    memcpy(dst+first,w->data,n-first);
    if (off+n > w->consumed) w->consumed = (off+n) & ~1u;
    return n;
}
