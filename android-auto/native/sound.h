/* Speech from Android Auto (prompts, assistant) through the car: kept here until the menu software has got Audi's prompt
 * connection ("sound on"), then given to a small player (aa-sound). Nothing here makes the session wait. */
#ifndef AA_SOUND_H
#define AA_SOUND_H
#include <stddef.h>
void snd_setup(const char *const *player);      /* program and arguments, 0-terminated: 16 kHz mono S16LE on its input */
void snd_start(void);                           /* the phone starts a piece of speech */
void snd_data(const unsigned char *pcm, size_t n);
void snd_stop(void);                            /* ... and has sent all of it */
void snd_grant(int on);                         /* the menu software: the music is down, go / the connection is gone */
void snd_end(void);                             /* phone gone: silence */
int  snd_wanted(void);                          /* 1 = we need the connection (told to the menu software) */
#endif
