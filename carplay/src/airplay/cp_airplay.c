/* AirPlay receiver orchestration. See cp_airplay.h. Clean-room; our own code. */
#include "cp_airplay.h"
#include "cp_bplist.h"
#include "cp_plist.h"
#include "cp_appair.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CP_AP_SCREEN "6d6d6933-0000-4000-8000-000000000001"

void airplay_init(struct airplay *a, const char *name, int width, int height)
{
    memset(a, 0, sizeof *a);
    strncpy(a->name, name ? name : "CarPlay", sizeof a->name - 1);
    a->width = width;
    a->height = height;
    a->next_port = 7100;      /* TCP/UDP ports we hand the iPhone for the event/timing/media channels */
}

static int alloc_port(struct airplay *a) { return a->next_port++; }

/* Serialise doc as a binary plist into the airplay's scratch buffer and point resp at it.
 * Takes ownership of doc (frees it). Sets resp to 500 on failure. */
static void reply_bplist(struct airplay *a, struct pl *doc, struct cp_rtsp_resp *resp)
{
    unsigned char *body;
    size_t blen = 0;
    if (!doc) { resp->status = 500; resp->status_text = "Internal Server Error"; return; }
    body = bp_write(doc, &blen);
    pl_free(doc);
    if (!body) { resp->status = 500; resp->status_text = "Internal Server Error"; return; }
    free(a->scratch);
    a->scratch = body;
    a->scratch_len = blen;
    resp->status = 200;
    resp->status_text = "OK";
    resp->content_type = "application/x-apple-binary-plist";
    resp->body = a->scratch;
    resp->body_len = a->scratch_len;
}

static void say(struct airplay *a, const char *f, ...)
{ char b[300]; va_list v; if (!a->log) return; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v); a->log(b); }
void airplay_set_session(struct airplay *a, struct ap_pair *pair, const struct ap_channels *ch, int fps, void (*log)(const char *line))
{ a->pair = pair; a->ch = ch; a->fps = fps; a->log = log; }

/* SETUP carries a binary plist: the first one opens the session (event and timing ports), one with "streams" opens those. */
static void handle_setup(struct airplay *a, const struct cp_rtsp_req *req, struct cp_rtsp_resp *resp)
{
    struct pl *body = (req->body && req->body_len >= 8) ? bp_read(req->body, req->body_len) : NULL;
    const struct pl *streams = body ? pl_get(body, "streams") : NULL;
    struct pl *reply = pl_dict();
    long long v; int bad = 0;

    if (!a->event_port) {
        int keep = 0, phone = 0;
        if (body && !pl_get_int(body, "timingPort", &v)) phone = (int)v;
        if (body && pl_get(body, "keepAliveLowPower")) keep = -1;
        if (a->ch) { if (a->ch->session(a->ch->ctx, phone, &a->event_port, &a->timing_port, &keep)) { a->event_port = 0; bad = 1; } }
        else { a->event_port = alloc_port(a); a->timing_port = alloc_port(a); keep = 0; }
        if (!bad) {
            pl_set(reply, "eventPort", pl_int(a->event_port));
            pl_set(reply, "timingPort", pl_int(a->timing_port));
            if (keep > 0) pl_set(reply, "keepAlivePort", pl_int(keep));
            say(a, "session opened: event port %d, timing port %d", a->event_port, a->timing_port);
        }
    }
    if (!bad && streams && pl_kind(streams) == PLK_ARRAY && pl_count(streams) > 0) {
        struct pl *out = pl_array();
        int i, n = pl_count(streams);
        for (i = 0; i < n && a->nstreams < CP_AP_MAX_STREAMS; i++) {
            const struct pl *s = pl_child_at(streams, i);
            long long type = 0, id = 0;
            struct pl *sd;
            int port = 0, control = 0;
            pl_get_int(s, "type", &type);
            if (a->ch) {
                char salt[48]; uint8_t key[32];
                if (pl_get_int(s, "streamConnectionID", &id)) { say(a, "stream %d has no number: refused", (int)type); continue; }
                sprintf(salt, "DataStream-Salt%llu", (unsigned long long)id);
                if (!a->pair || !a->pair->verified || ap_hkdf(a->pair->shared, 32, salt, "DataStream-Output-Encryption-Key", key)
                    || a->ch->stream(a->ch->ctx, (int)type, key, &port, &control)) { say(a, "stream %d: refused", (int)type); continue; }
            } else port = alloc_port(a);
            if (type == 110) a->video_streams++; else a->audio_streams++;
            { const char *at = pl_get_string(s, "audioType"); long long f = 0; pl_get_int(s, "audioFormat", &f); say(a, "stream %d opened on port %d%s%s, format 0x%llx", (int)type, port, at ? ", " : "", at ? at : "", f); }
            sd = pl_dict();
            a->streams[a->nstreams].type = (int)type;
            a->streams[a->nstreams].port = port;
            a->nstreams++;
            pl_set(sd, "type", pl_int(type));
            pl_set(sd, "dataPort", pl_int(port));     /* the TCP/UDP port the iPhone sends this stream to */
            if (control) pl_set(sd, "controlPort", pl_int(control));
            if (a->ch) pl_set(sd, "streamConnectionID", pl_int(id));
            pl_append(out, sd);
        }
        pl_set(reply, "streams", out);
    }
    pl_free(body);
    if (bad) { pl_free(reply); reply = 0; }
    reply_bplist(a, reply, resp);
}

static void handle_teardown(struct airplay *a, const struct cp_rtsp_req *req, struct cp_rtsp_resp *resp)
{
    struct pl *body = (req->body && req->body_len >= 8) ? bp_read(req->body, req->body_len) : NULL;
    const struct pl *streams = body ? pl_get(body, "streams") : NULL; int i, k, n = streams ? pl_count(streams) : 0;
    if (!n) { if (a->ch) a->ch->close(a->ch->ctx, 0); a->nstreams = 0; a->event_port = a->timing_port = 0; a->recording = 0; say(a, "the phone ended the session"); }
    for (i = 0; i < n; i++) {
        long long t = 0; if (pl_get_int(pl_child_at(streams, i), "type", &t)) continue;
        if (a->ch) a->ch->close(a->ch->ctx, (int)t);
        for (k = 0; k < a->nstreams; k++) if (a->streams[k].type == (int)t) { a->streams[k] = a->streams[--a->nstreams]; break; }
        say(a, "the phone closed stream %d", (int)t);
    }
    pl_free(body); resp->status = 200; resp->status_text = "OK";
}
void airplay_connection(struct airplay *a)
{
    if (a->ch) a->ch->close(a->ch->ctx, 0);
    if (a->pair) ap_pair_connection(a->pair);
    a->nstreams = 0; a->event_port = a->timing_port = 0; a->recording = 0;
}
static void reply_bytes(struct airplay *a, struct cp_rtsp_resp *resp, const char *type, const uint8_t *b, size_t n)
{
    unsigned char *c = malloc(n ? n : 1); if (!c) { resp->status = 500; resp->status_text = "Internal Server Error"; return; }
    memcpy(c, b, n); free(a->scratch); a->scratch = c; a->scratch_len = n;
    resp->status = 200; resp->status_text = "OK"; resp->content_type = type; resp->body = c; resp->body_len = n;
}
static int ends(const char *s, const char *e) { size_t a = strlen(s), b = strlen(e); return a >= b && !strcmp(s + a - b, e); }

void airplay_free(struct airplay *a)
{
    free(a->scratch);
    a->scratch = NULL;
    a->scratch_len = 0;
}

void airplay_set_fairplay(struct airplay *a, const struct cp_fp_provider *fp)
{
    a->fp = fp;
}

/* a knob with a press, Back and Home, tilting in two directions: 4 bytes: buttons, X, Y, turn */
static const unsigned char knob[] = {
    0x05, 0x01, 0x09, 0x08, 0xa1, 0x01,                                     /* a multi-axis controller */
    0x05, 0x09, 0x09, 0x01, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x81, 0x02,     /* press */
    0x05, 0x0c, 0x0a, 0x23, 0x02, 0x0a, 0x24, 0x02, 0x95, 0x02, 0x81, 0x02, 0x95, 0x05, 0x81, 0x03,     /* Home, Back, 5 bits unused */
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02,     /* X, Y */
    0x09, 0x38, 0x95, 0x01, 0x81, 0x06, 0xc0 };                             /* the wheel */
static struct pl *latency(int type, const char *kind)
{ struct pl *d = pl_dict(); pl_set(d, "type", pl_int(type)); if (kind) pl_set(d, "audioType", pl_string(kind)); pl_set(d, "inputLatencyMicros", pl_int(0)); pl_set(d, "outputLatencyMicros", pl_int(0)); return d; }
static struct pl *format(int type, const char *kind, long out, long in)
{ struct pl *d = pl_dict(); pl_set(d, "type", pl_int(type)); pl_set(d, "audioType", pl_string(kind)); pl_set(d, "audioOutputFormats", pl_int(out)); if (in) pl_set(d, "audioInputFormats", pl_int(in)); return d; }
static struct pl *resource(int id)
{ struct pl *d = pl_dict(); pl_set(d, "resourceID", pl_int(id)); pl_set(d, "transferType", pl_int(1)); pl_set(d, "transferPriority", pl_int(100)); pl_set(d, "takeConstraint", pl_int(100)); pl_set(d, "borrowConstraint", pl_int(100)); pl_set(d, "unborrowConstraint", pl_int(100)); return d; }
/* GET /info: what this car is and can do. Sound is offered (the phone wants a place for it) but not played yet. */
static struct pl *build_info(const struct airplay *a)
{
    static const char *const kinds[] = { 0, "default", "media", "telephony", "speechRecognition", "alert" };
    struct pl *r = pl_dict(), *l, *d, *m; int i;
    if (!r) return NULL;
    pl_set(r, "name", pl_string(a->name)); pl_set(r, "model", pl_string("MMI3G,1")); pl_set(r, "manufacturer", pl_string("MMI"));
    pl_set(r, "sourceVersion", pl_string(CP_AP_SOURCE_VERSION)); pl_set(r, "statusFlags", pl_int(4)); pl_set(r, "features", pl_int(418060152546LL));
    if (a->pair) { l = pl_array(); pl_append(l, pl_string(a->pair->device)); pl_set(r, "deviceID", pl_string(a->pair->device)); pl_set(r, "bluetoothIDs", l); }
    pl_set(r, "keepAliveLowPower", pl_bool(1)); pl_set(r, "rightHandDrive", pl_bool(0));
    /* the phone may take the screen and the sound whenever it wants */
    m = pl_dict(); l = pl_array(); pl_append(l, resource(1)); if (!a->no_sound) pl_append(l, resource(2)); pl_set(m, "resources", l); l = pl_array();
    d = pl_dict(); pl_set(d, "appStateID", pl_int(1)); pl_set(d, "speechMode", pl_int(-1)); pl_append(l, d);
    d = pl_dict(); pl_set(d, "appStateID", pl_int(2)); pl_set(d, "state", pl_bool(0)); pl_append(l, d);
    d = pl_dict(); pl_set(d, "appStateID", pl_int(3)); pl_set(d, "state", pl_bool(0)); pl_append(l, d);
    pl_set(m, "appStates", l); pl_set(r, "modes", m);
    l = pl_array(); for (i = 0; i < 6; i++) pl_append(l, latency(100, kinds[i])); pl_append(l, latency(101, 0)); pl_append(l, latency(101, "default")); pl_append(l, latency(102, "default")); if (a->no_sound) pl_free(l); else pl_set(r, "audioLatencies", l);
    /* 16-bit PCM: 0x10 16 kHz mono, 0x40 24 kHz mono, 0x8000 48 kHz stereo, 0x4000 48 kHz mono */
    l = pl_array(); pl_append(l, format(100, "compatibility", 0x8000 | 0x4000 | 0x40 | 0x10, 0x10)); pl_append(l, format(101, "compatibility", 0x8000 | 0x4000, 0)); pl_append(l, format(100, "default", 0x8000 | 0x4000 | 0x40 | 0x10, 0x10));
    pl_append(l, format(100, "alert", 0x8000 | 0x4000, 0)); pl_append(l, format(100, "media", 0x8000, 0)); pl_append(l, format(100, "telephony", 0x40 | 0x10, 0x40 | 0x10)); pl_append(l, format(100, "speechRecognition", 0x40 | 0x10, 0x40 | 0x10));
    pl_append(l, format(101, "default", 0x8000 | 0x4000, 0)); pl_append(l, format(102, "media", 0x8000, 0)); if (a->no_sound) pl_free(l); else pl_set(r, "audioFormats", l);
    d = pl_dict(); pl_set(d, "uuid", pl_string(CP_AP_SCREEN)); pl_set(d, "widthPixels", pl_int(a->width)); pl_set(d, "heightPixels", pl_int(a->height));
    pl_set(d, "widthPhysical", pl_int(174)); pl_set(d, "heightPhysical", pl_int(104)); pl_set(d, "maxFPS", pl_int(a->fps ? a->fps : 25)); pl_set(d, "features", pl_int(2)); pl_set(d, "primaryInputDevice", pl_int(3));      /* knob only */
    l = pl_array(); pl_append(l, d); pl_set(r, "displays", l);
    d = pl_dict(); pl_set(d, "uuid", pl_string("1")); pl_set(d, "name", pl_string("Knob")); pl_set(d, "displayUUID", pl_string(CP_AP_SCREEN)); pl_set(d, "hidProductID", pl_int(1)); pl_set(d, "hidVendorID", pl_int(2)); pl_set(d, "hidCountryCode", pl_int(0)); pl_set(d, "hidDescriptor", pl_data(knob, sizeof knob));
    l = pl_array(); pl_append(l, d); pl_set(r, "hidDevices", l);
    return r;
}

void airplay_set_trace(struct airplay *a, void (*fn)(void *, const struct cp_rtsp_req *), void *tctx)
{
    a->trace = fn;
    a->tctx = tctx;
}

void airplay_rtsp_handler(const struct cp_rtsp_req *req, struct cp_rtsp_resp *resp, void *ctx)
{
    struct airplay *a = ctx;

    if (a->trace) a->trace(a->tctx, req);

    if (a->pair && !strcmp(req->method, "POST") && (ends(req->uri, "/pair-setup") || ends(req->uri, "/pair-verify"))) {
        static struct ap_tlv t; int v = ends(req->uri, "/pair-verify"), was = a->pair->verified; const uint8_t *b = req->body ? req->body : (const uint8_t *)"";
        a->pair->why = 0; if (v) ap_pair_verify(a->pair, b, req->body_len, &t); else ap_pair_setup(a->pair, b, req->body_len, &t);
        if (a->pair->why) say(a, "%s: refused: %s", v ? "pair-verify" : "pair-setup", a->pair->why);
        if (!was && a->pair->verified) say(a, "PAIRED: the phone and the car know each other, encryption is on");
        reply_bytes(a, resp, "application/octet-stream", t.b, t.n);
        return;
    }
    if (a->pair && !strcmp(req->method, "POST") && ends(req->uri, "/auth-setup")) {
        static uint8_t o[8192]; int n = ap_auth_setup(a->pair, req->body ? req->body : (const uint8_t *)"", req->body_len, o, sizeof o);
        if (n < 0) { say(a, "auth-setup: refused: %s", a->pair->why ? a->pair->why : "?"); resp->status = 500; resp->status_text = "Internal Server Error"; return; }
        say(a, "auth-setup answered with the Apple identity"); reply_bytes(a, resp, "application/octet-stream", o, (size_t)n);
        return;
    }
    if (a->ch && !(a->pair && a->pair->verified) && strcmp(req->uri, "/info")) { say(a, "%s before pairing: refused", req->method); resp->status = 403; resp->status_text = "Forbidden"; return; }
    if (!strcmp(req->method, "POST") && (ends(req->uri, "/command") || ends(req->uri, "/feedback"))) {
        struct pl *b = ends(req->uri, "/command") && req->body_len >= 8 ? bp_read(req->body, req->body_len) : 0; const char *t = b ? pl_get_string(b, "type") : 0;
        if (t) say(a, "the phone says: %s", t); pl_free(b); resp->status = 200; resp->status_text = "OK"; return;
    }

    if ((!strcmp(req->method, "GET") || !strcmp(req->method, "POST")) && ends(req->uri, "/info")) {
        reply_bplist(a, build_info(a), resp);
        return;
    }

    if (strcmp(req->method, "POST") == 0 && strcmp(req->uri, "/fp-setup") == 0) {
        unsigned char reply[160];
        size_t rlen = 0;
        if (!a->fp) { resp->status = 501; resp->status_text = "Not Implemented"; return; }
        if (cp_fp_handle(a->fp, req->body, req->body_len, reply, sizeof reply, &rlen) != 0) {
            resp->status = 400; resp->status_text = "Bad Request"; return;
        }
        {
            unsigned char *body = malloc(rlen ? rlen : 1);
            if (!body) { resp->status = 500; resp->status_text = "Internal Server Error"; return; }
            memcpy(body, reply, rlen);
            free(a->scratch);
            a->scratch = body;
            a->scratch_len = rlen;
        }
        resp->status = 200;
        resp->status_text = "OK";
        resp->content_type = "application/octet-stream";
        resp->body = a->scratch;
        resp->body_len = a->scratch_len;
        return;
    }

    if (strcmp(req->method, "SETUP") == 0) { handle_setup(a, req, resp); return; }

    if (strcmp(req->method, "TEARDOWN") == 0) { handle_teardown(a, req, resp); return; }
    if (!strcmp(req->method, "RECORD")) { a->recording = 1; say(a, "RECORD: the phone starts sending"); }

    /* RECORD, SET_PARAMETER, GET_PARAMETER, FLUSH: accepted; no body needed yet. These carry volume,
     * playback and timing once the media path exists. */
    if (strcmp(req->method, "RECORD") == 0 || strcmp(req->method, "SET_PARAMETER") == 0 ||
        strcmp(req->method, "GET_PARAMETER") == 0 || strcmp(req->method, "FLUSH") == 0) {
        resp->status = 200; resp->status_text = "OK";
        return;
    }

    resp->status = 501;
    resp->status_text = "Not Implemented";
}
