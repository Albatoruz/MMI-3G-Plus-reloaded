/* nwspeek: ASKS Audi's Wi-Fi service (/dev/scp_nws) for the hotspot's name and keys, changes nothing.
 * Keys are never printed: only their length and a CRC-32, to compare with the laptop's saved password. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#define ME "AANWS"
static unsigned crc32(const unsigned char *p, int n)
{
    unsigned c = 0xffffffffu; int k;
    while (n--) { c ^= *p++; for (k = 0; k < 8; k++) c = c & 1 ? (c >> 1) ^ 0xedb88320u : c >> 1; }
    return ~c;
}
static void show(char *m)
{   /* the text inside keylist={ ... } is replaced by length and CRC of each quoted item */
    char *k = strstr(m, "keylist="), *p, *q;
    if (k && (p = strchr(k, '{')) && (q = strchr(p, '}'))) {
        char out[400]; int o = 0; char *s = p + 1;
        *q = 0; printf("%.*s{", (int)(p - m), m);
        while ((s = strchr(s, '\'')) != 0) {
            char *e = strchr(s + 1, '\''); if (!e) break;
            o += sprintf(out + o, " (length %d, crc %08x)", (int)(e - s - 1), crc32((unsigned char *)s + 1, (int)(e - s - 1)));
            s = e + 1; if (o > 300) break;
        }
        printf("%s }%s\n", out, q + 1); return;
    }
    printf("%s\n", m);
}
static void say(int fd, const char *q) { if (write(fd, q, strlen(q)) != (int)strlen(q)) printf("refused: %s\n", strerror(errno)); }
int main(int c, char **v)
{
    static char buf[16384]; int fd, rd, n = 0, r, i, got = 0, want = 4; char q[200];
    static const char *ask[] = { "NWS_IEEE80211_getSSID", "NWS_IEEE80211_getKeylist", "NWS_IEEE80211_getEncryptionMode", "NWS_IEEE80211_getAuthenticationMode" };
    setvbuf(stdout, 0, _IONBF, 0); alarm(8);
    if ((fd = open(c > 1 ? v[1] : "/dev/scp_nws", O_RDWR)) < 0) { printf("open: %s\n", strerror(errno)); return 1; }
    rd = c > 2 ? open(v[2], O_RDONLY) : fd;      /* PC test only: answers from a second file */
    say(fd, "CTRL REGS " ME " GCF_Version='1.0' INFO='look' VERSION='1.0' CONFIG={ };");
    say(fd, "CTRL REGA " ME " ADDR=" ME " ;"); say(fd, "CTRL REGF " ME " ;");
    for (i = 0; i < 4; i++) { sprintf(q, "CALL " ME ":%d %s interface='uap0' ;", i + 1, ask[i]); say(fd, q); }
    while (got < want && (r = read(rd, buf + n, sizeof buf - 1 - n)) > 0) {
        for (i = n; i < n + r; i++) if (!buf[i]) buf[i] = ' ';
        n += r; buf[n] = 0;
        for (;;) {
            int qq = 0; for (i = 0; i < n && (qq || buf[i] != ';'); i++) if (buf[i] == '\'') qq = !qq;
            if (i == n) break;
            buf[i] = 0; { char *m = buf; while (isspace((unsigned char)*m)) m++; if (strstr(m, ME ":")) { show(m); got++; } else if (!strncmp(m, "ERR", 3)) show(m); }
            n -= i + 1; memmove(buf, buf + i + 1, n + 1);
        }
    }
    close(fd); printf("answers %d of %d\n", got, want); return got == want ? 0 : 1;
}
