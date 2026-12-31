/* App connect's side of the line, played by a script; and Android Auto holding the port first. */
#include "cp_keys.h"
#include <winsock2.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <direct.h>
static int fails, shows, hides, agains, windows, quits, ends;
static void show(int on) { if (on) shows++; else hides++; } static void again(void) { agains++; } static void window(int on) { windows += on ? 1 : 10; }
#define OK(c, w) do { int k_ = !!(c); printf("  %s  %s\n", k_ ? "ok  " : "FAIL", w); fails += !k_; } while (0)
static struct sockaddr_in at(int p) { struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(p); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); return a; }
static void *old_aa(void *x)      /* Android Auto: holds the port until "quit" */
{ SOCKET l = *(SOCKET *)x, s = accept(l, 0, 0); char b[16] = ""; recv(s, b, 15, 0); quits = !strcmp(b, "quit\n"); closesocket(s); usleep(300000); closesocket(l); return 0; }
static SOCKET c; static char got[4096];
static void say(const char *t) { send(c, t, (int)strlen(t), 0); }
static const char *hear(void) { int r; got[0] = 0; usleep(150000); r = recv(c, got, sizeof got - 1, 0); got[r > 0 ? r : 0] = 0; return got; }
static const char *keys(void) { static char k[64]; int n = 0, x; usleep(80000); while ((x = cp_keys_next()) != 0 && n < 63) k[n++] = (char)x; k[n] = 0; return k; }
static void end(void) { ends++; }
int main(void)
{
    struct cp_keys_screen s = { show, again, window, end }; struct sockaddr_in a; SOCKET l; WSADATA w; pthread_t t; int port = 5391, i; DWORD to = 1000; FILE *f; char big[2000]; static char dir[300], stop[320];
    setvbuf(stdout, 0, _IONBF, 0); WSAStartup(MAKEWORD(2, 2), &w); snprintf(dir, sizeof dir, "%s/cp-fakeaa", getenv("TEMP")); snprintf(stop, sizeof stop, "%s/stop", dir); _mkdir(dir); remove(stop);
    l = socket(AF_INET, SOCK_STREAM, 0); a = at(port); if (bind(l, (void *)&a, sizeof a) || listen(l, 2)) { printf("RESULT: FAIL (port busy)\n"); return 1; } pthread_create(&t, 0, old_aa, &l);
    OK(!cp_keys_start(port, dir, &s), "starts while Android Auto holds the port");
    pthread_join(t, 0);
    for (i = 0; i < 40; i++) { usleep(100000); c = socket(AF_INET, SOCK_STREAM, 0); if (!connect(c, (void *)&a, sizeof a)) break; closesocket(c); }
    OK(quits, "Android Auto was asked to quit"); f = fopen(stop, "r"); OK(f != 0, "... and not to start again before the next MMI start"); if (f) fclose(f);
    OK(i < 40, "App connect gets through"); setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (void *)&to, sizeof to);
    say("uncover\nstatus\nnight 1\ndrive 0\nseq 1\n"); hear(); OK(strstr(got, "status phone=0 open=0 ") && strstr(got, "seq 1\n"), "answers the state and the number"); OK(cp_keys_linked(), "knows App connect is there");
    say("right\nok\n"); OK(!*keys(), "no movement for CarPlay while nobody sees it");
    cp_keys_state(1, 1); OK(strstr(hear(), "status phone=1 open=1 ") != 0, "tells at once that CarPlay is in front: the keys are ours");
    say("right ~w123 e124 q125 @126\nright\nleft\nok\nback\nhome\n"); OK(!strcmp(keys(), "rrlpbh"), "knob, press, back, home, with time stamps");
    say("media\nnavigation\ntel\nsearch\n"); OK(!strcmp(keys(), "MNTS"), "MEDIA, NAV, TEL, voice button");
    say("hold up\n"); usleep(900000); say("hold end\n"); i = (int)strlen(keys()); OK(i >= 3 && i <= 5, "a held direction repeats"); usleep(400000); OK(!*keys(), "... and stops when let go");
    say("swipe y 0 3\nswipe x 1 30\n"); OK(!strcmp(keys(), "d<<<<"), "swipes on the pad, at most 4 steps");
    say("pad 10 10 11 11 90 0\n"); OK(!*keys(), "one tap does nothing"); say("pad 10 10 11 11 90 0\n"); OK(!strcmp(keys(), "p"), "a double tap presses");
    say("again\nwindow 1\nwindow 0\nshow\n"); usleep(80000); OK(agains == 3 && windows == 11 && !shows, "Audi changed the screen, or the camera is off: CarPlay shown again");
    memset(big, 'x', sizeof big); big[1998] = '\n'; big[1999] = 0; say(big); say("\nright\n"); OK(strchr(keys(), 'r') != 0, "a line that is too long does no harm");
    say("right\nright\nhide\nseq 2\n"); hear(); OK(hides == 1 && !*keys() && strstr(got, "open=0") && strstr(got, "seq 2\n"), "a menu key: CarPlay goes, waiting movements are dropped, keys are Audi's");
    say("show\n"); usleep(80000); OK(shows == 1, "opened again from the menu"); say("quit\n"); usleep(80000); OK(ends == 1, "App connect ends CarPlay");
    for (i = 0; i < 60; i++) say("right\n"); cp_keys_state(1, 1); usleep(50000); for (i = 0; i < 60; i++) say("right\n"); OK(strlen(keys()) <= 24, "a flood of turns does not pile up");
    cp_keys_state(0, 0); cp_keys_wait(1); OK(strstr(hear(), "open=1 ") && strstr(got, "app=carplay"), "waiting for the iPhone: the keys are ours already"); say("right\nok\n"); OK(!*keys() && ends == 1, "... the knob does nothing then");
    say("back\n"); usleep(80000); OK(ends == 2, "... BACK ends CarPlay"); say("hide\n"); usleep(80000); OK(ends == 3, "... a menu key too"); cp_keys_state(1, 1); say("back\n"); OK(!strcmp(keys(), "b") && ends == 3, "with the picture there BACK is CarPlay's own again");
    hear(); cp_keys_stop(); usleep(50000); i = recv(c, got, sizeof got - 1, 0); got[i > 0 ? i : 0] = 0; OK(strstr(got, "open=0") != 0, "at the end the keys go back to Audi first"); OK(recv(c, got, 10, 0) <= 0, "... then the line closes");
    printf("RESULT: %s\n", fails ? "FAIL" : "PASS"); return !!fails;
}
