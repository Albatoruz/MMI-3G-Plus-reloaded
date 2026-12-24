/* btpeek: LOOKS at the MMI's Bluetooth program, changes nothing.
 *   btpeek PID     1. asks over /dev/scp_pss which Bluetooth services are supported and enabled
 *                  2. finds the places we would use in the program's memory (opened read only)
 * Only answers addressed to us are printed; Bluetooth addresses never are. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#ifdef __QNXNTO__
#include <devctl.h>
#include <sys/procfs.h>
#include <sys/mman.h>
#endif

#define ME "AABTPEEK"

static void show(char *s)
{   /* mask xx:xx:xx:xx:xx:xx */
    char *p; int i;
    for (p = s; strlen(p) >= 17; p++) {
        for (i = 0; i < 17; i++) if (i % 3 == 2 ? p[i] != ':' : !isxdigit((unsigned char)p[i])) break;
        if (i == 17) { memset(p, '*', 17); p += 16; }
    }
    printf("%s\n", s);
}

static int say(int fd, const char *q) { int n = write(fd, q, strlen(q)); printf("sent %d of %d\n", n, (int)strlen(q)); return n; }

/* The device hands messages only to a registered name; reading waits, so alarm() ends us (closing = unregistering). */
int ask(const char *dev)
{
    static char buf[16384]; int fd = open(dev, O_RDWR), n, k;
    if (fd < 0) { printf("open %s: %s\n", dev, strerror(errno)); return 1; }
    say(fd, "CTRL REGS " ME " GCF_Version='1.0' INFO='look' VERSION='1.0' CONFIG={ };");
    say(fd, "CTRL REGA " ME " ADDR=" ME " ;");
    say(fd, "CTRL REGF " ME " ;");
    say(fd, "CALL " ME ":1 BSS_GAP_SupportedServicesGet ;");
    for (k = 0; k < 8; k++) {
        if ((n = read(fd, buf, sizeof buf - 1)) <= 0) { printf("read: %s\n", n ? strerror(errno) : "0"); break; }
        buf[n] = 0; show(buf);
        if (!strncmp(buf, "RESP", 4)) break;
    }
    close(fd); return 0;
}

static const struct { const char *name; const unsigned char *b; int n; } want[] = {
    { "service id AHA",      (const unsigned char *)"\x14\x3d\xd5\xd0\x9c\x48\x11\xe0\x90\x57\x9c\xdf\x03\x41\x48\x41", 16 },
    { "service id SPPCRD",   (const unsigned char *)"\xcc\xc7\xdb\x80\x79\xe2\x11\xd9\x96\x69\x08\x00\x20\x0c\x9a\x66", 16 },
    { "text SPPCRD reject",  (const unsigned char *)"CALL BSS_GAP_ServiceReject:%d BSS_SPPCRD_Reject", 47 },
    { "text HSPGW reject",   (const unsigned char *)"CALL BSS_GAP_ServiceReject:%d BSS_HSPGW_Reject", 46 },
};

#ifdef __QNXNTO__
int peek(int pid)
{
    static procfs_mapinfo m[2048]; char path[64]; int fd, n = 0, i, k; unsigned total = 0;
    sprintf(path, "/proc/%d/as", pid);
    if ((fd = open(path, O_RDONLY)) < 0) { printf("open %s: %s\n", path, strerror(errno)); return 1; }
    if ((i = devctl(fd, DCMD_PROC_MAPINFO, m, sizeof m, &n)) != 0) { printf("mapinfo: %s\n", strerror(i)); return 1; }
    printf("%d mapped areas\n", n); if (n > 2048) n = 2048;
    for (i = 0; i < n; i++) {
        unsigned char *b, *p; unsigned sz = (unsigned)m[i].size; int r;
        if (m[i].flags & MAP_PHYS || sz < 0x1000 || sz > 0x200000 || total > 0x2000000) continue;
        if (!(b = malloc(sz))) continue;
        if (lseek64(fd, m[i].vaddr, SEEK_SET) != -1 && (r = read(fd, b, sz)) > 64) {
            total += r;
            for (p = b; p < b + r - 48; p++) for (k = 0; k < 4; k++)
                if (*p == want[k].b[0] && !memcmp(p, want[k].b, want[k].n))
                    printf("%s at %08x (area %08x size %x flags %08x)\n", want[k].name,
                           (unsigned)m[i].vaddr + (unsigned)(p - b), (unsigned)m[i].vaddr, sz, m[i].flags);
        }
        free(b);
    }
    printf("read %u KB\n", total / 1024); close(fd); return 0;
}
#else
int peek(int pid) { (void)pid; return 0; }
#endif

int main(int c, char **v)
{
    if (c < 2) { fprintf(stderr, "usage: btpeek PID [device]\n"); return 2; }
    setvbuf(stdout, 0, _IOLBF, 0); alarm(8); peek(atoi(v[1])); return ask(c > 2 ? v[2] : "/dev/scp_pss");
}
