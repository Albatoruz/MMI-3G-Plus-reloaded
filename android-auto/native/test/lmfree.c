/* MMI: releases our own layer 90 after aa-hu was ended without its clean end. Refuses while aa-hu runs (its port answers). */
#include <arpa/inet.h>
#include <devctl.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
int main(void)
{
    unsigned id = 90; int e, fd = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in s;
    memset(&s, 0, sizeof s); s.sin_family = AF_INET; s.sin_port = htons(5300); s.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (!connect(fd, (struct sockaddr *)&s, sizeof s)) { printf("aa-hu runs: nothing done\n"); return 1; }
    close(fd); fd = open("/dev/layermanager", O_RDWR); if (fd < 0) { perror("layermanager"); return 1; }
    e = devctl(fd, (int)0x80040501, &id, sizeof id, 0); printf("release layer 90: %s\n", e ? strerror(e) : "ok"); close(fd); return e != 0;
}
