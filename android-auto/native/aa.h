/* aa-hu: Android Auto head unit for the Audi MMI 3G+ (QNX 6.3.2, SH4) and, for tests, the PC.
 * Personal-use project. Ported from the working Python prototype (aa-carplay/pc/hu.py); message
 * layout as in the BMW CIC project's libcicaa (PolyForm Noncommercial 1.0.0) and aasdk/openauto.
 * C99 that the QNX 6.3.2 gcc 3.3.5 accepts; single-threaded main loop. */
#ifndef AA_H
#define AA_H
#include <stddef.h>
#include <stdint.h>

/* ---- logging ---- */
void aa_log(const char *fmt, ...);
double aa_uptime(void);                 /* seconds since start */
uint64_t aa_mono_us(void);

/* ---- transport (USB accessory bulk pipes, or TCP) ---- */
typedef struct aa_transport {
    void *ctx;
    int (*send)(void *ctx, const unsigned char *b, int n);              /* n or <0 */
    int (*recv)(void *ctx, unsigned char *b, int n, int timeout_ms);    /* >0 bytes, 0 timeout, <0 gone */
    void (*close)(void *ctx);
} aa_transport_t;

/* USB: wait up to wait_s for a phone, switch it to accessory mode, open the bulk pipes.
 * 0 ok, -1 no phone/timeout, -2 accessory present but unusable. */
int aa_usb_open(aa_transport_t *t, int wait_s);
/* 1: a phone found in accessory mode gets a USB reset (like unplugging it) instead of only the AOA restart */
extern int aa_usb_hard;
extern int aa_ping;                     /* 1 = Wi-Fi: ask the phone for a sign of life, a lost one is noticed in 6 s */
/* Wi-Fi: the phone's head unit server; where = address or "192.168.1.*". 0 ok, -1 nobody there, -3 told to stop */
int aa_wifi_open(aa_transport_t *t, const char *where, int port, int wait);
extern const char *aa_wifi_too;           /* "listen:5288": while waiting for a USB phone, a phone may also call over Wi-Fi */
extern int aa_via_wifi;                   /* 1 = this session came over Wi-Fi */
extern char aa_wifi_ready[600];           /* while we wait for the phone's call, this file holds our number (aa-bt reads it); "" = none */
void aa_wifi_ready_mark(int on);
int aa_wifi_try(aa_transport_t *t);       /* one quick look for a Wi-Fi call: 0 = connected */
/* 'a' accessory, 'n' normal phone, 0 none (for the replug wait) */
int aa_usb_state(void);
/* called about ten times a second while waiting for a phone, so commands are answered then too (may be NULL) */
extern int (*aa_idle)(void);            /* 1 = quit wanted */
int aa_nap(double seconds);
/* 1 = keep the phone connected but let it send no pictures (App-Connect is not on the screen) */
extern void (*aa_exit)(void);
extern volatile int aa_hidden;
void aa_night(int on);                  /* dark or light map; may come before a session */
extern int aa_swipe_clicks;             /* the touchpad's swipe clicks for one step (file aa-swipe-clicks; default 3) */
extern int aa_proto_minor, aa_nav_type;                /* Android Auto version we ask for: 1.6 (file aa-proto-1.1 = 1.1) */
extern int aa_ud_style, aa_arrow_ms;      /* held up/down: 0 taps, 1 held down, 2 repeated downs (file aa-arrow-ud); interval (aa-arrow-ms) */
extern int aa_arrow_repeat;             /* 1 (default) = a held arrow repeats as taps; 0 = held down on the phone (file aa-arrow-held, a test) */
void aa_driving(int on);                /* above Audi's TV lock speed: Android Auto's driving restrictions; may come before a session */

/* ---- protobuf writer / reader ---- */
typedef struct { unsigned char b[4096]; size_t n; } pb_t;
void pb_init(pb_t *p);
void pb_var(pb_t *p, uint64_t v);
void pb_u(pb_t *p, int field, uint64_t v);
void pb_s32(pb_t *p, int field, int32_t v);
void pb_bytes(pb_t *p, int field, const void *d, size_t n);
void pb_str(pb_t *p, int field, const char *s);
void pb_msg(pb_t *p, int field, const pb_t *m);
/* first varint value of field; returns 1 if found */
int pb_get_u(const unsigned char *d, size_t n, int field, uint64_t *out);

/* ---- link: frames + TLS ---- */
enum { CH_CONTROL = 0, CH_INPUT = 1, CH_SENSOR = 2, CH_VIDEO = 3, CH_MEDIA = 4, CH_SPEECH = 5,
       CH_SYSTEM = 6, CH_MIC = 7, CH_NAV = 8,
       CH_CLUSTER = 9, CH_CINPUT = 10,
       CH_MAX = 11 };
extern int aa_key_mark;                 /* the key path log: the next video message is the changed picture (main follows it) */
void aa_path_film(int r, double in_ms, double rd_ms);
void aa_path_stamp(char *line);          /* takes App connect's key path stamps off a line (and keeps them for the log) */
extern const char *aa_cluster_file;     /* the switch file for the cluster's map video (default /mnt/efs-persist/mmi3gplus/aa-cluster-video) */
extern unsigned long aa_cluster_max;
extern double aa_cluster_interval;
void aa_cluster_rate(double r);        /* laptop test: change it during a session */  /* > 0: at most one cluster picture per this many seconds */  /* how many bytes of it are kept */
extern const char *aa_cluster_save;     /* where its first frames are kept for a check on the laptop */
enum { F_FIRST = 1, F_LAST = 2, F_COMPLETE = 3, F_CONTROL = 4, F_ENC = 8 };

typedef struct aa_msg { int ch, flags, id; const unsigned char *body; size_t n; } aa_msg_t;

int aa_link_init(aa_transport_t *t);
void aa_link_free(void);
int aa_send(int ch, int msgid, const void *body, size_t n, int control);   /* 0 ok */
/* next complete message within timeout_ms: 1 got, 0 timeout, <0 error/gone */
int aa_recv(aa_msg_t *m, int timeout_ms);
/* TLS (head unit = client). crt/key are PEM files. 0 ok */
int aa_tls_prepare(const char *crt_path, const char *key_path);     /* once, before a phone calls (also done by the handshake if needed) */
int aa_tls_handshake(const char *crt_path, const char *key_path);
void aa_tls_on(void);                    /* after AUTH_COMPLETE: frames are encrypted */

/* ---- outputs / inputs ---- */
#define MIC_CHUNK 1024          /* 512 samples = 32 ms of 16 kHz mono S16LE */
typedef struct aa_sinks {
    void (*video)(const unsigned char *h264, size_t n);
    void (*audio)(int ch, const unsigned char *pcm, size_t n);
    void (*audio_state)(int ch, int on);           /* a piece of sound begins / has been sent completely (may be NULL) */
    int (*mic_open)(void);                         /* 0 = microphone available and started */
    int (*mic_chunk)(unsigned char *out);          /* 1 = one MIC_CHUNK copied (non-blocking) */
    void (*mic_close)(void);
    void (*nav)(const char *line);                 /* the phone's turn-by-turn, one text line (may be NULL) */
} aa_sinks_t;

/* ---- session ---- */
typedef struct aa_opts {
    const char *crt, *key;
    int margin_w, margin_h, dpi;
    int res;                 /* picture format asked for: 0/1 = 800x480, 2 = 1280x720 (margins count from that size) */
    int par;                 /* pixel shape, width / height x 10000; 0 = square */
    int unacked;             /* pictures the phone may send before we confirm one, 0 = 1 */
    int seconds;                         /* stop after N s (tests), 0 = never */
} aa_opts_t;
/* one session on an open link; returns 0 clean end, 1 user quit, <0 error/phone gone */
int aa_session_run(const aa_opts_t *o, const aa_sinks_t *s, int (*poll_cmd)(char *buf, size_t n));

#endif
