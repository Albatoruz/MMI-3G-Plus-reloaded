/*
 * AirPlay receiver (head unit side): answers the phone's control requests: pairing (cp_appair), GET /info, SETUP (channels:
 * cp_apmedia), RECORD, TEARDOWN, /command, /feedback. Field names and values: facts seen in bmw-cic-mmi. Our own code.
 * CarPlay over the cable does not use FairPlay (/fp-setup): the car proves itself with /auth-setup.
 *
 * It plugs into cp_rtsp as a handler; the ctx is a struct airplay the caller owns.
 */
#ifndef CP_AIRPLAY_H
#define CP_AIRPLAY_H

#include <stddef.h>
#include "cp_rtsp.h"
#include "cp_fairplay.h"

#define CP_AP_MAX_STREAMS 4

struct ap_stream { int type; int port; };   /* type: iPhone's stream type; port: the one we allocated */

struct ap_pair;
/* The channels of a session (cp_apmedia.c). Without it ports are only handed out (tests of the control part). Each returns 0 or -1. */
struct ap_channels {
    int  (*session)(void *ctx, int phone_timing_port, int *event_port, int *timing_port, int *keepalive_port);
    int  (*stream)(void *ctx, int type, const uint8_t key[32], int *data_port, int *control_port);   /* control_port stays 0 for a screen */
    void (*close)(void *ctx, int type);                                     /* 0 = everything */
    void *ctx;
};

struct airplay {
    char name[64];            /* receiver name shown while connecting */
    int width, height;        /* display size (800 x 480 on the MMI) */
    const struct cp_fp_provider *fp;  /* FairPlay backend (NULL -> /fp-setup answers 501) */
    int event_port, timing_port;      /* allocated at session SETUP */
    int next_port;                    /* simple port allocator */
    struct ap_stream streams[CP_AP_MAX_STREAMS];
    int nstreams;
    unsigned char *scratch;   /* holds the last serialised reply body until it is written */
    size_t scratch_len;
    /* Optional request trace (for the diagnostic card: capture what the iPhone actually asks for on
     * the car). Called before each request is handled, with method/uri/type/length only - never body
     * contents, so no personal data is logged. NULL -> off. */
    void (*trace)(void *tctx, const struct cp_rtsp_req *req);
    void *tctx;
    struct ap_pair *pair;             /* who we are and the pairing (cp_appair); 0: /pair-... answer 501 */
    const struct ap_channels *ch;
    int no_sound;                     /* a test: tell the phone this car plays no sound */
    int fps;                          /* the most pictures a second we ask for */
    int recording;                    /* RECORD came: the phone sends */
    int video_streams, audio_streams;
    void (*log)(const char *line);
};
#define CP_AP_SOURCE_VERSION "950.7.1"

void airplay_init(struct airplay *a, const char *name, int width, int height);
void airplay_free(struct airplay *a);
void airplay_set_session(struct airplay *a, struct ap_pair *pair, const struct ap_channels *ch, int fps, void (*log)(const char *line));

/* Install the FairPlay backend used for POST /fp-setup. Kept swappable: the real transform is a
 * separate decision (see PLAN "DRM gate"); cp_fp_stub() is for wiring tests only, never a car run. */
void airplay_set_fairplay(struct airplay *a, const struct cp_fp_provider *fp);

/* Install the request trace (see struct airplay). Pass NULL fn to turn it off. */
void airplay_set_trace(struct airplay *a, void (*fn)(void *, const struct cp_rtsp_req *), void *tctx);

void airplay_connection(struct airplay *a);     /* a control connection begins or has ended: everything of the old one is closed */

/* cp_rtsp handler (ctx = struct airplay *). */
void airplay_rtsp_handler(const struct cp_rtsp_req *req, struct cp_rtsp_resp *resp, void *ctx);

#endif /* CP_AIRPLAY_H */
