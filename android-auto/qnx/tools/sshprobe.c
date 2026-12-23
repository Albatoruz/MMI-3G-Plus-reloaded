/* Connects to an address/port, prints how long connect took and the first bytes received (SSH greeting).
 * exit 0 = greeting received. usage: sshprobe ADDRESS PORT SECONDS */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
int main(int argc, char **argv)
{
    struct sockaddr_in a; int s, n; char b[128]; fd_set r; struct timeval tv; time_t t0 = time(0);
    if (argc != 4) return 2;
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)atoi(argv[2]));
    a.sin_addr.s_addr = inet_addr(argv[1]);
    s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0 || connect(s, (struct sockaddr *)&a, sizeof a)) { printf("probe %s:%s connect: %s\n", argv[1], argv[2], strerror(errno)); return 1; }
    FD_ZERO(&r); FD_SET(s, &r); tv.tv_sec = atoi(argv[3]); tv.tv_usec = 0;
    n = select(s + 1, &r, 0, 0, &tv);
    if (n <= 0) { printf("probe %s:%s connected, NO greeting in %s s\n", argv[1], argv[2], argv[3]); return 1; }
    n = recv(s, b, sizeof b - 1, 0);
    if (n <= 0) { printf("probe %s:%s connection closed without greeting\n", argv[1], argv[2]); return 1; }
    b[n] = 0; printf("probe %s:%s greeting after %ld s: %s\n", argv[1], argv[2], (long)(time(0) - t0), b);
    return 0;
}
