/* Turns the phone's live H.264 into an endless MP4 (or AVI) "file" with a constant frame rate. See avilive.c.
 * Not thread safe: the caller locks. Times are microseconds. */
#ifndef AVILIVE_H
#define AVILIVE_H
#define AVILIVE_SIZE 0x70000000L        /* size the file claims to have */
#define AVILIVE_WAIT (-2)               /* read: data not there yet, ask again */
#define AVILIVE_GONE (-3)               /* read: data already dropped */
typedef struct avilive avilive_t;
extern long avilive_sample;              /* bytes per picture in the MP4 films (32 KB to 256 KB); set before avilive_new. Default 81920 */
/* phone picture is vis_w x vis_h in the top-left corner; coded size rounded up to 16 */
avilive_t *avilive_new(int vis_w, int vis_h, int fps, int lead_frames, void (*log)(const char *, ...));
/* call before the first push. fmt: AVILIVE_AVI (default), AVILIVE_MP4 (frames padded with zero bytes),
 * AVILIVE_MP4F (padded with filler NAL units). samples: MP4 length in frames, 0 = 20 minutes */
#define AVILIVE_AVI 0
#define AVILIVE_MP4 1
#define AVILIVE_MP4F 2
/* as AVILIVE_MP4, 6 hours: the index sends the player round and round through the same 50 MB, so no position ever gets near 2 GB */
#define AVILIVE_MP4R 3
void avilive_format(avilive_t *a, int fmt, long samples);
long avilive_too_big(avilive_t *a);    /* biggest picture so far that did not fit (0 = none) */
long avilive_size(avilive_t *a);        /* claimed file size; valid once avilive_ready() */
void avilive_free(avilive_t *a);
/* one video message from the phone (Annex B: parameter sets or one frame) */
void avilive_push(avilive_t *a, const unsigned char *d, int n);
int avilive_ready(avilive_t *a);        /* parameter sets known: file can be offered */
void avilive_restart(avilive_t *a, long long now);     /* a player opened the file: begin again at offset 0 */
void avilive_tick(avilive_t *a, long long now);        /* call often: produces the frames that are due */
long avilive_read(avilive_t *a, long off, unsigned char *buf, long n);
void avilive_idle(avilive_t *a, int forget);      /* nobody reads any more; forget: a new phone session, wait for its parameter sets */
int avilive_waiting(avilive_t *a);      /* pictures from the phone not yet in the file */
int avilive_want_key(avilive_t *a);     /* 1 once when the phone should send a key frame */
void avilive_stats(avilive_t *a, char *s, int n);
/* the key path log: the next pushed picture is followed: 1 waiting in the queue, 2 in the film, 3 read by the player (0 none) */
void avilive_mark_next(avilive_t *a);
int avilive_mark_state(avilive_t *a);
#endif
