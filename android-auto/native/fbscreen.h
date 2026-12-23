/* Live picture on the MMI's screen: H.264 in, decoded and drawn into our own layer (docs/APP-CONNECT.md section 8). */
#ifndef FBSCREEN_H
#define FBSCREEN_H
void fbs_boost(int ms);                             /* before fbs_open: ms of every 100 at higher priority, 0 = off */
int  fbs_open(void (*log)(const char *, ...));      /* once; shows nothing yet. 0 = ok */
void fbs_session(void);                             /* a new stream starts */
void fbs_push(unsigned char *d, int n);             /* one or more whole NAL units; changed in place. Shows the layer with the first picture */
int  fbs_want_key(void);                            /* 1 = ask the phone for a full picture (not more than every 2 s) */
void fbs_allow(int on);                             /* 0 = App-Connect is closed: pictures do not come to the front by themselves */
void fbs_cover(int on);                             /* 1 = reversing camera is on: neither show nor hide anything */
int  fbs_show(void);                                /* our picture on the screen (again, e.g. after reversing) */
enum { PG_NONE = -1, PG_CONNECT, PG_SETUP, PG_START = 5 };         /* PG_SETUP + 2 * focused row + autostart */
void fbs_pages(const char *file);                   /* before use: pages.bin (native/pages/make_pages.py) */
int  fbs_page(int n);                               /* draw a page and bring it to the front. 0 = ok */
void fbs_hide(void);                                /* Audi's menu */
void fbs_window(int on);                            /* Audi's layer, holding only one of its small windows, in front of ours */
int  fbs_ready(void);                               /* 1 = the layer still holds a picture of this session */
void fbs_tick(void);                                /* often, from the main loop: sign of life, processor share */
void fbs_burst(void);                               /* a button for Android Auto: more processor time for a moment */
void fbs_yield(void);                               /* a button for Audi: no priority over Audi's programs for a moment */
int  fbs_rescued(void);                             /* 1 = the watchdog has brought Audi's menu back meanwhile (told once) */
void fbs_left(void);                                /* another picture has taken the screen: nothing to hide any more */
void fbs_decoder(int on);                           /* 0 = the video chip decodes: no raised priority for us (also before fbs_open) */
void fbs_close(void);
#endif
