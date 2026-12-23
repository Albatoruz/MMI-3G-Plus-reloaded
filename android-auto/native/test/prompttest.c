/* MMI, parked, no phone: plays aa-hu's part towards the menu software (port 5300), so that Audi's prompt connection comes up, and
 * runs one command inside each connection. aa-hu must be stopped before. prompttest COMMAND...  Ends by itself; a closed socket
 * makes the menu software give the connection back in any case. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
static int c; static char b[2048]; static int n; static double t0;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void say(const char *s) { write(c, s, strlen(s)); }
static void state(int s) { char l[120]; sprintf(l, "status phone=0 open=0 autostart=1 page=-1 row=0 cover=0 sound=%d\n", s); say(l); }
/* 1 "sound on", 2 "sound off", 0 nothing in time, -1 menu software gone */
static int hear(double secs)
{
    double e = now() + secs; int got = 0;
    while (!got && now() < e) {
        fd_set f; struct timeval tv; char *q; int r;
        FD_ZERO(&f); FD_SET(c, &f); tv.tv_sec = 0; tv.tv_usec = 50000;
        if (select(c + 1, &f, 0, 0, &tv) <= 0) continue;
        r = read(c, b + n, sizeof b - 1 - n); if (r <= 0) return -1;
        n += r; b[n] = 0;
        while ((q = strchr(b, '\n')) != 0) {
            *q = 0;
            if (!strncmp(b, "seq", 3)) { char a[80]; sprintf(a, "%.60s\n", b); say(a); }
            else { printf("%6.1f   menu: %s\n", now() - t0, b); if (!strcmp(b, "sound on")) got = 1; if (!strcmp(b, "sound off")) got = 2; }
            n -= q + 1 - b; memmove(b, q + 1, n + 1);
        }
        if (n >= (int)sizeof b - 1) n = 0;
    }
    return got;
}
int main(int a, char **v)
{
    struct sockaddr_in s; int l, i, r, one = 1; fd_set f; struct timeval tv;
    setvbuf(stdout, 0, _IONBF, 0); signal(SIGPIPE, SIG_IGN); alarm(100); t0 = now();
    l = socket(AF_INET, SOCK_STREAM, 0); setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&s, 0, sizeof s); s.sin_family = AF_INET; s.sin_port = htons(5300); s.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(l, (struct sockaddr *)&s, sizeof s) || listen(l, 1)) { printf("port 5300 is in use\n"); return 1; }
    FD_ZERO(&f); FD_SET(l, &f); tv.tv_sec = 30; tv.tv_usec = 0;
    if (select(l + 1, &f, 0, 0, &tv) <= 0) { printf("the menu software does not come\n"); return 1; }
    c = accept(l, 0, 0); printf("%6.1f menu software connected\n", now() - t0);
    state(0); if (hear(1) < 0) return 1;
    for (i = 1; i < a; i++) {
        double t = now();
        state(1); r = hear(6);
        printf("%6.1f %s after %.1f s: %s\n", now() - t0, r == 1 ? "CONNECTION UP" : r == 2 ? "REFUSED" : "NO ANSWER", now() - t, v[i]);
        if (r < 0) return 1;
        if (r == 1) { system(v[i]); printf("\n"); }
        state(0); if (hear(2) < 0) return 1;
    }
    close(c); return 0;
}
