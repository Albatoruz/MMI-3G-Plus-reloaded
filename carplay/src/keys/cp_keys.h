/* The MMI's real knob and buttons for CarPlay. "App connect", the part of our Android Auto project inside Audi's menu, takes the keys from
 * Audi while the program at 127.0.0.1:5300 says "open", and gives them back when it says "closed" or stops answering. CarPlay takes that
 * place while it runs. Nothing of Android Auto is changed: its own switch stops it until the next MMI start.
 * Without App connect in the MMI nobody calls, and everything is as before. */
#ifndef CP_KEYS_H
#define CP_KEYS_H
struct cp_keys_screen { void (*show)(int on); void (*again)(void); void (*window)(int on); void (*quit)(void); };     /* called from the keys' own thread */
/* aadir = Android Auto's folder in the MMI's memory (0 = none). 0 = started; the port may come later */
int  cp_keys_start(int port, const char *aadir, const struct cp_keys_screen *s);
void cp_keys_wait(int on);     /* before the first picture our own pictures are up: the keys are ours, and BACK or a menu key ends CarPlay */
void cp_keys_state(int phone, int on_screen);
/* the next movement, 0 = none: r l turn, u d < > pushed, p press, b back, h home, M music, N maps, T phone, S Siri */
int  cp_keys_next(void);
int  cp_keys_linked(void);       /* App connect is there */
void cp_keys_stop(void);
#endif
