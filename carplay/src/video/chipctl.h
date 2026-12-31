/* aa-hu's side of the video chip player aa-chip (chipplay.c): starts it, tells it what to show, notices when it ends or hangs.
 * Never waits: everything happens in chip_tick(), which the main loop calls often. */
#ifndef CHIPCTL_H
#define CHIPCTL_H
enum { CHIP_SHOWN = 1, CHIP_HIDDEN = 2, CHIP_LOST = 4, CHIP_DEAD = 8, CHIP_BACK = 16, CHIP_GONE = 32 };   /* BACK: after DEAD, it may be used again */
int chip_stalled(void);
int chip_ending(void);       /* the last session's player is still putting Audi's values back: do not start the film for the next one yet */        /* it stopped answering: our own decoder shows the picture, we wait for the player to end */
void chip_setup(const char *program, const char *blank, const char *film);
void chip_link(int on);         /* a session with the phone runs */
void chip_want(int on);         /* App connect is open */
void chip_ready(int on);        /* the live film can be opened */
void chip_window(int on);     /* Audi's layer, holding only one of its small windows, in front of our picture */
void chip_again(void);          /* Audi has changed the screen: show ours once more */
int  chip_tick(void);           /* what happened: SHOWN, HIDDEN; LOST = bring Audi's menu back yourself; DEAD = use the own decoder from now on */
int  chip_shown(void);
int  chip_quick(void);          /* 1 = it is prepared: "show" takes only a moment */
int  chip_prepared(void);       /* CarPlay project change: "@ready" has come, our decoder may go in before "play" */
int  chip_dead(void);
void chip_finish(double max_s); /* before the program ends: wait until everything is put back */
#endif
