/* Offers the live video as a file (QNX resource manager). See livefile_qnx.c. */
#ifndef LIVEFILE_H
#define LIVEFILE_H
/* path must be absolute; the real file of that name (if any) is hidden while we run. 0 = ok */
extern int livefile_20min;
int livefile_start(const char *path, int vis_w, int vis_h, int fps, int lead, void (*log)(const char *, ...));
void livefile_push(const unsigned char *d, int n);
void livefile_session(void);      /* a new phone session starts */
int livefile_ready(void);         /* 1 = the file is there and this session's picture format is known */
int livefile_want_key(void);
void livefile_stop(void);
#endif
