/* Installed launcher. Listen to the same read-only ch8 reports as the SD
 * menu. No graphics, USB or audio ownership until a deliberate release. */
static int wait_for_back(void)
{
    unsigned char b[1024];
    uint64_t down = 0;
    int fd = open("/dev/ipc/ch8", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 1;
    for (;;) {
        int n = read(fd, b, sizeof b);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return 1;
        if (n != 27 || b[14] != 1) continue;
        uint64_t now = aa_mono_us();
        if (b[0] || b[3] || b[6] || b[7] || (b[1] & ~64)) down = 0;
        else if (b[1] & 64) {
            if (!down) down = now;
        } else if (down) {
            if (now-down >= 2000000ULL && now-down <= 6000000ULL) {
                close(fd);
                return 0;
            }
            down = 0;
        }
    }
}
