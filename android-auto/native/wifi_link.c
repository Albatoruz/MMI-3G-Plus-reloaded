/* Android Auto over Wi-Fi: connects to the phone's "head unit server" (TCP 5277). QNX and Windows. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aa.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <process.h>
#define getpid _getpid
#define CLOSE closesocket
#define AGAIN (WSAGetLastError() == WSAEWOULDBLOCK || WSAGetLastError() == WSAEINPROGRESS)
#else
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#define CLOSE close
#define AGAIN (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR)
#endif
#define FIRST 96                /* the car's hotspot gives out .96 to .111 */
#define COUNT 16

static struct { int s; } L = { -1 };
const char *aa_wifi_too; int aa_via_wifi; char aa_wifi_ready[600];
/* aa-bt tells the phone to call only while this file says that we listen: after a session we start again and need ~20 s first (car, 2026-12-25) */
void aa_wifi_ready_mark(int on)
{
    static int marked; FILE *f;
    if (!aa_wifi_ready[0] || on == marked) return;
    marked = on;
    if (!on) { remove(aa_wifi_ready); return; }
    if ((f = fopen(aa_wifi_ready, "w")) != 0) { fprintf(f, "%d\n", (int)getpid()); fclose(f); }
}

static int wait_s(int s, int wr, int ms)
{
    fd_set f; struct timeval tv; FD_ZERO(&f); FD_SET(s, &f); tv.tv_sec = ms / 1000; tv.tv_usec = (ms % 1000) * 1000;
    return select(s + 1, wr ? 0 : &f, wr ? &f : 0, 0, &tv);
}
static int w_send(void *c, const unsigned char *b, int n)
{
    int at = 0; double end = aa_uptime() + 5;
    while (at < n) {
        int r = send(L.s, (const char *)b + at, n - at, 0);
        if (r > 0) { at += r; continue; }
        if (r < 0 && !AGAIN) return -1;
        if (aa_uptime() > end) { aa_log("Wi-Fi: the phone takes nothing for 5 s"); return -1; }
        wait_s(L.s, 1, 200);
    }
    return n;
}
static int w_recv(void *c, unsigned char *b, int n, int ms)
{
    int r = wait_s(L.s, 0, ms);
    if (r > 0) {
        r = recv(L.s, (char *)b, n, 0);
        if (r > 0) return r;
        if (r == 0 || !AGAIN) return -1;
    }
    return 0;
}
static void w_close(void *c) { if (L.s >= 0) CLOSE(L.s); L.s = -1; }

static int begin(const char *ip, int port)
{
    struct sockaddr_in a; int s = (int)socket(AF_INET, SOCK_STREAM, 0), one = 1, big = 65536;
    if (s < 0) return -1;
#ifdef _WIN32
    { u_long y = 1; ioctlsocket(s, FIONBIO, &y); }
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&one, sizeof one); setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char *)&big, sizeof big);
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = inet_addr(ip);
    if (connect(s, (struct sockaddr *)&a, sizeof a) && !AGAIN) { CLOSE(s); return -1; }
    return s;
}
static int is_up(int s) { struct sockaddr_in a; socklen_t n = sizeof a; return !getpeername(s, (struct sockaddr *)&a, &n); }

static void nonblock(int s)
{
#ifdef _WIN32
    u_long y = 1; ioctlsocket(s, FIONBIO, &y);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
}
/* The normal wireless start: the phone was told our address over Bluetooth and calls us. The door stays open between sessions. */
static int answer(aa_transport_t *t, int port, int wait)
{
    static int door = -1; struct sockaddr_in a; socklen_t n = sizeof a; int one = 1, s; double end = aa_uptime() + wait;
    if (door < 0) {
        door = (int)socket(AF_INET, SOCK_STREAM, 0);
        if (door < 0) { aa_nap(2); return -1; }
        setsockopt(door, SOL_SOCKET, SO_REUSEADDR, (char *)&one, sizeof one);
        memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = INADDR_ANY;
        if (bind(door, (struct sockaddr *)&a, sizeof a) || listen(door, 2)) { aa_log("Wi-Fi: port %d is taken", port); CLOSE(door); door = -1; aa_nap(2); return -1; }
        nonblock(door); aa_log("Wi-Fi: waiting for the phone's call on port %d", port);
    }
    aa_wifi_ready_mark(1);
    do {
        n = sizeof a; s = (int)accept(door, (struct sockaddr *)&a, &n);
        if (s >= 0) {
            aa_wifi_ready_mark(0);
            nonblock(s); setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&one, sizeof one);
            L.s = s; t->ctx = &L; t->send = w_send; t->recv = w_recv; t->close = w_close;
            aa_log("Wi-Fi: the phone calls from %s", inet_ntoa(a.sin_addr)); aa_via_wifi = 1; return 0;
        }
        if (aa_nap(0.1)) return -3;
    } while (aa_uptime() < end);
    return -1;
}

int aa_wifi_try(aa_transport_t *t) { return aa_wifi_too ? aa_wifi_open(t, aa_wifi_too, 5277, 0) : -1; }

/* where: "listen:5288" = let the phone call; an address, or "192.168.1.*" = ask all addresses of the car's hotspot at once. 0 ok, -1 nobody, -3 told to stop */
int aa_wifi_open(aa_transport_t *t, const char *where, int port, int wait)
{
    double end = aa_uptime() + wait; const char *star = strchr(where, '*'); int n = star ? COUNT : 1, i, s[COUNT], hit;
    if (!strncmp(where, "listen:", 7)) return answer(t, atoi(where + 7), wait);
    while (aa_uptime() < end) {
        char ip[COUNT][32]; double stop = aa_uptime() + 1.5;
        for (i = 0; i < n; i++) {
            if (star) snprintf(ip[i], sizeof ip[i], "%.*s%d", (int)(star - where), where, FIRST + i); else snprintf(ip[i], sizeof ip[i], "%s", where);
            s[i] = begin(ip[i], port);
        }
        for (hit = -1; hit < 0 && aa_uptime() < stop; ) {
            if (aa_nap(0.05)) { for (i = 0; i < n; i++) if (s[i] >= 0) CLOSE(s[i]); return -3; }
            for (i = 0; i < n && hit < 0; i++) if (s[i] >= 0 && wait_s(s[i], 1, 0) > 0 && is_up(s[i])) hit = i;
        }
        for (i = 0; i < n; i++) if (i != hit && s[i] >= 0) CLOSE(s[i]);
        if (hit >= 0) {
            L.s = s[hit]; t->ctx = &L; t->send = w_send; t->recv = w_recv; t->close = w_close;
            aa_log("Wi-Fi: phone at %s, port %d", ip[hit], port); aa_via_wifi = 1; return 0;
        }
        if (aa_nap(2)) return -3;
    }
    return -1;
}
