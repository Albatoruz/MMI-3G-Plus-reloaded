/* Offers the live video as a file (QNX resource manager). See livefile_qnx.c. */
#ifndef LIVEFILE_H
#define LIVEFILE_H
/* path must be absolute; the real file of that name (if any) is hidden while we run. 0 = ok */
extern int livefile_20min;
int livefile_start(const char *path, int vis_w, int vis_h, int fps, int lead, void (*log)(const char *, ...));
void livefile_push(const unsigned char *d, int n);
void livefile_session(void);      /* a new phone session starts */
long livefile_too_big(void);      /* biggest phone picture that did not fit into the film (0 = none) */
void livefile_resync(void);       /* the same session goes on in a new film (the chip takes over again) */
int livefile_ready(void);         /* 1 = the file is there and this session's picture format is known */
int livefile_want_key(void);
void livefile_stop(void);
/* the key path log: follow the next pushed picture; times (ms after the push) into the film and read by Audi's player.
 * livefile_mark_times: 0 nothing to tell, 1 done (in_ms, rd_ms), 2 lost (not read within 3 s; in_ms -1 if never in the film) */
void livefile_mark(void);
int livefile_mark_times(double *in_ms, double *rd_ms);
#endif
