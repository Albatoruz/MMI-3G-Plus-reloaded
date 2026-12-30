/* Plays one video file with Audi's running media engine (io-media-nvidia) WITHOUT the media menu (MME),
 * so the selected source (Bluetooth music) stays selected.
 * Same calls as Audi's own mme-becker (docs/APP-CONNECT.md): our own "trackplayer" graph, no sound output
 * unless one is asked for. */
#ifndef IOMPLAY_H
#define IOMPLAY_H
int  iom_open(const char *name);                          /* our own player; -1 + errno. Closing the fd destroys it */
int  iom_output(int fd, const char *url);                 /* sound output, e.g. "mixer:DSPOUT_TDM2_20"; returns its id */
int  iom_input(int fd, const char *path, long long id);   /* the file to play */
int  iom_play(int fd);
int  iom_stop(int fd);
int  iom_input_off(int fd);
int  iom_status(int fd, unsigned out[6]);                 /* raw status words */
int  iom_time(int fd, unsigned out[8]);                   /* raw time words */
int  iom_error(int fd, unsigned out[4]);                  /* raw last error */
int  iom_rect(int fd, const int *src, const int *dst);     /* where the picture goes (720x480 grid); NULL = Audi's own fit. Counts for every player */
#endif
