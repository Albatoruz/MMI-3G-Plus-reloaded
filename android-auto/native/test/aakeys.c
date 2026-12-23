/* aakeys: passes text lines from stdin to aa-hu's command port (127.0.0.1:5300). Run over SSH by car/knob.py. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
int main(void)
{
    struct sockaddr_in a; char b[128]; int s = -1;
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(5300); a.sin_addr.s_addr = htonl(0x7f000001);
    setvbuf(stdout, 0, _IONBF, 0);
    while (fgets(b, sizeof b, stdin)) {
        int i, ok = 0;
        for (i = 0; i < 2 && !ok; i++) {
            if (s < 0) { s = socket(AF_INET, SOCK_STREAM, 0); if (connect(s, (struct sockaddr *)&a, sizeof a)) { close(s); s = -1; break; } }
            ok = send(s, b, strlen(b), 0) == (int)strlen(b);
            if (!ok) { close(s); s = -1; }
        }
        printf("%s %s", ok ? "sent" : "Android Auto is not running, not sent:", b);
    }
    return 0;
}
