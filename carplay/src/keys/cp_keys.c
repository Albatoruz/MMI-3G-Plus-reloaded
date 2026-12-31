#include "cp_keys.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifdef _WIN32
#include <winsock2.h>
typedef SOCKET sk; typedef int slen;
#define CLOSE closesocket
#define WAITING (WSAGetLastError() == WSAEWOULDBLOCK)
static void nonblock(sk s) { u_long o = 1; ioctlsocket(s, FIONBIO, &o); }
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
typedef int sk; typedef socklen_t slen;
#define INVALID_SOCKET (-1)
#define CLOSE close
#define WAITING (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
static void nonblock(sk s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
#endif
#define NC 3
#define NQ 24                     /* more waiting movements are out of date */
static struct { sk s; int used, n; char b[256], told[120]; } cl[NC];
static struct cp_keys_screen scr; static const char *aa; static int port, have, notes;
static volatile int run, phone, open_, linked, waiting;
static sk ls = INVALID_SOCKET; static pthread_t th; static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static char q[NQ]; static int qn; static char held; static double held_at, held_next, tap_at;

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void put(char k, int n) { pthread_mutex_lock(&mx); while (n-- > 0 && qn < NQ) q[qn++] = k; pthread_mutex_unlock(&mx); }
static void drop(void) { pthread_mutex_lock(&mx); qn = 0; pthread_mutex_unlock(&mx); held = 0; }
int cp_keys_next(void) { int k = 0; pthread_mutex_lock(&mx); if (qn) { k = q[0]; memmove(q, q + 1, --qn); } pthread_mutex_unlock(&mx); return k; }
void cp_keys_state(int p, int o) { phone = p; open_ = o; if (o) waiting = 0; }
void cp_keys_wait(int on) { waiting = on; }
int cp_keys_linked(void) { return linked; }

static void address(struct sockaddr_in *a) { memset(a, 0, sizeof *a); a->sin_family = AF_INET; a->sin_port = htons((unsigned short)port); a->sin_addr.s_addr = htonl(INADDR_LOOPBACK); }
/* Android Auto has the port: its own way to end until the next MMI start is a file "stop", then "quit" */
static void ask_aa(void)
{
    struct sockaddr_in a; char p[200]; FILE *f; sk s;
    if (!aa) return;
    snprintf(p, sizeof p, "%s/stop", aa); if ((f = fopen(p, "w")) != 0) fclose(f); else return;      /* no folder: that is not Android Auto */
    s = socket(AF_INET, SOCK_STREAM, 0); if (s == INVALID_SOCKET) return;
    address(&a); if (!connect(s, (struct sockaddr *)&a, sizeof a)) { send(s, "quit\n", 5, 0); usleep(200000); printf("keys: Android Auto asked to stop until the next MMI start\n"); }
    CLOSE(s);
}
static int listen_(void)
{
    struct sockaddr_in a; sk s = socket(AF_INET, SOCK_STREAM, 0); if (s == INVALID_SOCKET) return -1;
#ifndef _WIN32
    { int one = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one); }      /* on Windows this would share the port */
#endif
    address(&a); if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 2)) { CLOSE(s); return -1; }
    nonblock(s); ls = s; printf("keys: waiting for App connect on port %d\n", port); return 0;
}
static void inform(int i, int always)
{
    char b[120]; snprintf(b, sizeof b, "status phone=%d open=%d autostart=1 page=-1 row=0 cover=0 wireless=0 sound=0 usb=%d app=carplay\n", phone, open_ || waiting, phone);
    if (!always && !strcmp(b, cl[i].told)) return;
    strcpy(cl[i].told, b); send(cl[i].s, b, (int)strlen(b), 0);
}
static char push(const char *w) { return !strcmp(w, "up") ? 'u' : !strcmp(w, "down") ? 'd' : !strcmp(w, "dleft") ? '<' : !strcmp(w, "dright") ? '>' : 0; }
static void line(int i, char *l)
{
    static const struct { const char *w; char k; } words[] = { { "left", 'l' }, { "right", 'r' }, { "ok", 'p' }, { "back", 'b' }, { "home", 'h' }, { "media", 'M' }, { "navigation", 'N' }, { "tel", 'T' }, { "search", 'S' } };
    char *t = strstr(l, " ~w"), b[64], c; int j, x, y, x2, y2, ms, joy;
    if (t) {                                          /* App connect's time stamps (ms, the MMI's clock): Audi's event, its hook, queued, written */
        double w = 0, e = 0, q_ = 0, a = 0, rx; struct timespec r; clock_gettime(CLOCK_REALTIME, &r); rx = r.tv_sec * 1000.0 + r.tv_nsec / 1e6;
        sscanf(t, " ~w%lf e%lf q%lf @%lf", &w, &e, &q_, &a); *t = 0;
        if (a > 0) printf("[%.2f] key path %.12s: Audi %.0f ms, App connect %.0f ms, its queue %.0f ms, to us %.0f ms\n", now(), l, w > 0 && e >= w && e - w < 60000 ? e - w : -1.0, q_ - e, a - q_, rx - a);
    }
    if (!strncmp(l, "seq ", 4)) { snprintf(b, sizeof b, "%.30s\n", l); send(cl[i].s, b, (int)strlen(b), 0); cl[i].told[0] = 0; inform(i, 1); return; }
    if (!strcmp(l, "status")) { linked = 1; inform(i, 1); return; }
    if (!strncmp(l, "note ", 5)) { if (!strncmp(l + 5, "close", 5) || !strncmp(l + 5, "press", 5) || notes++ < 100) printf("[%.2f] keys: App connect: %.100s\n", now(), l + 5); return; }
    if (waiting && (!strcmp(l, "back") || !strcmp(l, "hide"))) { printf("[%.2f] keys: %s before the first picture: CarPlay is to end\n", now(), l); if (scr.quit) scr.quit(); return; }
    if (!strcmp(l, "show")) { printf("[%.2f] keys: CarPlay opened in the menu\n", now()); if (open_) scr.again(); else scr.show(1); return; }
    if (!strcmp(l, "hide")) { printf("[%.2f] keys: Audi's screen wanted, CarPlay goes on behind it\n", now()); drop(); open_ = 0; scr.show(0); return; }
    if (!strcmp(l, "again") || !strcmp(l, "uncover")) { scr.again(); return; }
    if (!strcmp(l, "quit")) { printf("[%.2f] keys: CarPlay is to end\n", now()); if (scr.quit) scr.quit(); return; }      /* App connect: the user is done with CarPlay */
    if (!strncmp(l, "window ", 7)) { scr.window(l[7] == '1'); return; }
    if (!strcmp(l, "cover")) { drop(); return; }       /* the reversing camera: the player gives the screen up by itself */
    if (!strcmp(l, "hold end")) { held = 0; return; }
    if (!open_) return;                               /* nobody sees CarPlay: no movements for it */
    if (!strncmp(l, "hold ", 5)) { if ((c = push(l + 5)) != 0) { put(c, 1); held = c; held_at = now(); held_next = held_at + 0.45; } return; }
    if (!strncmp(l, "swipe ", 6)) { if (sscanf(l, "swipe %c %d %d", &c, &x, &y) == 3 && y > 0) { y = (y + 2) / 3; put(c == 'y' ? x ? 'u' : 'd' : x ? '<' : '>', y > 4 ? 4 : y); } return; }
    if (!strncmp(l, "pad ", 4)) {                     /* a double tap is a press: single ones happen by accident */
        if (sscanf(l, "pad %d %d %d %d %d %d", &x, &y, &x2, &y2, &ms, &joy) == 6 && !joy && ms < 500) { if (now() - tap_at < 0.6) { put('p', 1); tap_at = 0; } else tap_at = now(); }
        return;
    }
    if ((c = push(l)) != 0) { put(c, 1); return; }
    for (j = 0; j < (int)(sizeof words / sizeof *words); j++) if (!strcmp(l, words[j].w)) { put(words[j].k, 1); return; }
}
static void *serve(void *x)
{
    double next = 0, asked = 0; int i; (void)x;
    while (run) {
        double t = now();
        if (ls == INVALID_SOCKET && t >= next) { next = t + 0.3; if (listen_() && (!asked || t - asked > 10)) { asked = t; ask_aa(); } }
        if (ls != INVALID_SOCKET) {
            sk s = accept(ls, 0, 0);
            if (s != INVALID_SOCKET) {
                for (i = 0; i < NC && cl[i].used; i++) ;
                if (i == NC) CLOSE(s); else { int one = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one); nonblock(s); memset(&cl[i], 0, sizeof cl[i]); cl[i].s = s; cl[i].used = 1; }
            }
        }
        if (held && !open_) held = 0;
        if (held && t >= held_next) { if (t - held_at > 8) held = 0; else { held_next = t + 0.2; put(held, 1); } }      /* 8 s: its end got lost */
        for (i = 0; i < NC; i++) while (cl[i].used) {
            char *e = memchr(cl[i].b, '\n', cl[i].n); int r;
            if (e) { char l[256]; int k = (int)(e - cl[i].b); memcpy(l, cl[i].b, k); l[k] = 0; if (k && l[k - 1] == '\r') l[k - 1] = 0; cl[i].n -= k + 1; memmove(cl[i].b, e + 1, cl[i].n); line(i, l); continue; }
            if (cl[i].n >= (int)sizeof cl[i].b - 1) cl[i].n = 0;
            r = recv(cl[i].s, cl[i].b + cl[i].n, sizeof cl[i].b - 1 - cl[i].n, 0);
            if (r > 0) { cl[i].n += r; continue; }
            if (r == 0 || !WAITING) { CLOSE(cl[i].s); cl[i].used = 0; break; }
            inform(i, 0); break;
        }
        usleep(10000);
    }
    return 0;
}
int cp_keys_start(int p, const char *aadir, const struct cp_keys_screen *s)
{
    pthread_attr_t a;
#ifdef _WIN32
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
#endif
    port = p; aa = aadir; scr = *s; run = 1; qn = notes = 0; held = 0; phone = open_ = linked = waiting = 0;
    pthread_attr_init(&a); pthread_attr_setstacksize(&a, 65536); have = !pthread_create(&th, &a, serve, 0); return have ? 0 : -1;
}
void cp_keys_stop(void)
{
    int i; if (!have) return;
    phone = open_ = 0; usleep(60000); run = 0; pthread_join(th, 0); have = 0;      /* first "closed": Audi has its keys back at once */
    for (i = 0; i < NC; i++) if (cl[i].used) { CLOSE(cl[i].s); cl[i].used = 0; }
    if (ls != INVALID_SOCKET) { CLOSE(ls); ls = INVALID_SOCKET; }
}
