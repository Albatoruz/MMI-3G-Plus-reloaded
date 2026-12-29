/* Separate invocation after the menu process exits. POSIX cksum over the
 * source stream lets the card be checked without reading live flash twice. */
#include <sched.h>
static int copy_flash(void)
{
    static unsigned char buf[16384];
    uint32_t table[256], crc = 0;
    unsigned done = 0, expected = 128u << 20;
    int src, dst;
#ifdef __QNXNTO__
    struct sched_param priority = {0};
    priority.sched_priority = 8;
    if (sched_setscheduler(0, SCHED_RR, &priority) < 0) return 1;
#endif
    for (unsigned i = 0; i < 256; i++) {
        uint32_t v = (uint32_t)i << 24;
        for (int j = 0; j < 8; j++)
            v = (v << 1) ^ ((v >> 31) ? 0x04c11db7u : 0);
        table[i] = v;
    }
    src = open("/dev/fs0", O_RDONLY);
    if (src < 0) return 2;
    dst = open("fs0.partial", O_CREAT | O_EXCL | O_WRONLY, 0600);
    if (dst < 0) return 3;
    for (;;) {
        ssize_t n = read(src, buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 || n > expected - done) return 4;
        if (!n) break;
        for (int i = 0; i < n; i++)
            crc = (crc << 8) ^ table[(crc >> 24) ^ buf[i]];
        for (int off = 0; off < n;) {
            ssize_t w = write(dst, buf + off, n - off);
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) return 5;
            off += w;
        }
        done += n;
        if (!(done % (1024 * 1024))) {
            if (access("../fs0-backup.tag", F_OK) || fsync(dst)) return 6;
            fprintf(stderr, "%u MiB written\n", done >> 20);
            fflush(stderr);
        }
        usleep(10000);
    }
    if (close(dst) || close(src) || done != expected) return 7;
    for (unsigned v = done; v; v >>= 8)
        crc = (crc << 8) ^ table[(crc >> 24) ^ (v & 255)];
    printf("%u %u\n", (unsigned)~crc, done);
    return 0;
}
