/* Which layers the MMI's screen shows (Audi's /dev/layermanager; docs/APP-CONNECT.md). */
#ifndef LMSHOW_H
#define LMSHOW_H
#define LM_HMI        16     /* Audi's menu */
#define LM_FILE_VIDEO 37     /* video from the media engine */
#define LM_CAMERA     17     /* reversing camera, under Audi's menu */
int lm_show(const int *layers, int n);          /* top layer first, front display; -1 + errno */
int video_input(int on);                         /* the decoder's video input on/off, as Audi's player sets it; -1 + errno */
int video_camera(void);                         /* the shared input exactly as Audi sets it for the reversing camera (log 2026-12-23) */
int video_mode(int mode);                       /* 0 BOB (Audi's films: every second line), 1 WEAVE (all lines) */
int lm_screenshot(const char *file);            /* front display; -1 + errno */
#endif
