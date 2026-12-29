/* Only the latest BACK gesture state is kept in the listener's private RAM.
 * Never log raw ch8 messages or presses of other controls. */
static void back_state(const char *state)
{
    FILE *f = fopen("back-state", "w");
    if (f) { fprintf(f, "%s\n", state); fclose(f); }
}

static int wait_for_back(void)
{
    unsigned char b[1024];
    uint64_t down = 0, last = 0;
    int taps = 0, traffic = 0;
    int fd = open("/dev/ipc/ch8", O_RDONLY | O_CLOEXEC);
    if (fd < 0) { back_state("open-failed"); return 1; }
    back_state("waiting");
    for (;;) {
        int n = read(fd, b, sizeof b);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { back_state("read-failed"); break; }
        if (n != 27 || b[14] != 1) continue;
        uint64_t now = aa_mono_us();
        if (!traffic) { back_state("input-ready"); traffic = 1; }
        /* Knob detents and unrelated panel status may accompany BACK.
         * Reject key chords, but count the BACK edges independently. */
        if ((b[3] & 4) || (b[1] & ~64) || (b[0] & 0x5b)) {
            if (down || taps) back_state("interrupted");
            down = 0;
            taps = 0;
        } else if (b[1] & 64) {
            if (!down) {
                down = now;
                back_state("pressed");
            }
        } else if (down) {
            uint64_t duration = now - down;
            down = 0;
            if (duration >= 2000000ULL && duration <= 6000000ULL) {
                back_state("held");
                close(fd);
                return 0;
            }
            /* A second deliberate gesture for consoles that report taps
             * instead of keeping BACK asserted for the whole hold. */
            if (duration < 650000ULL) {
                if (!taps || now-last > 900000ULL) taps = 1;
                else if (now-last >= 50000ULL) ++taps;
                last = now;
                if (taps == 3) {
                    back_state("triple");
                    close(fd);
                    return 0;
                }
            } else taps = 0;
            back_state(duration > 6000000ULL ? "too-long" : taps == 2 ? "double" : "short");
        }
    }
    close(fd);
    return 1;
}
