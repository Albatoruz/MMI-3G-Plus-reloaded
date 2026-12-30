/* cpdsp on the car. vchip_qnx.c (Android Auto's, unchanged) is taken in here, for its way to the chip's memory. */
#include "vchip_qnx.c"
#include <sys/stat.h>
#include "cpdsp.c"
static unsigned char *cpd_file; static unsigned cpd_n; static int cpd_err;
/* Audi's driver uses the same window, so it stands still while we work, at most 512 words at a time */
static sigset_t cpd_was; static unsigned cpd_keep, cpd_words; static int cpd_held;
static void cpd_go(void) { if (cpd_held) { *pagereg = cpd_keep; if (*pagereg != cpd_keep) cpd_err = 1; kill(p_nvts, SIGCONT); sigprocmask(SIG_SETMASK, &cpd_was, 0); cpd_held = 0; cpd_words = 0; } }
static void cpd_hold(void)
{
    sigset_t all; if (cpd_held && ++cpd_words >= 512) { cpd_go(); sched_yield(); } if (cpd_held) return;
    sigfillset(&all); sigprocmask(SIG_BLOCK, &all, &cpd_was);
    if (kill(p_nvts, SIGSTOP)) { cpd_err = 1; sigprocmask(SIG_SETMASK, &cpd_was, 0); return; }
    cpd_keep = *pagereg; cpd_held = 1;
}
static unsigned c_rd(void *u, unsigned a) { cpd_hold(); return cpd_held ? d_rd(u, a) : 0xffffffffU; }
static void c_wr(void *u, unsigned a, unsigned v) { cpd_hold(); if (cpd_held) d_wr(u, a, v); }
static const vc_mem cm = { c_rd, c_wr, 0 };
int cpd_car_file(const char *path)
{
    struct stat st; int fd, r;
    if (!cpd_file) {
        fd = open(path, O_RDONLY); if (fd < 0 || fstat(fd, &st) || st.st_size > 0x100000 || !(cpd_file = malloc(st.st_size))) { printf("our decoder: no %s\n", path); if (fd >= 0) close(fd); return -1; }
        for (cpd_n = 0; cpd_n < st.st_size && (r = read(fd, cpd_file + cpd_n, st.st_size - cpd_n)) > 0; cpd_n += r) ; close(fd);
    }
    return file_ok(cpd_file, cpd_n) ? 0 : (printf("our decoder: %s\n", cpd_text(1)), -1);
}
int cpd_car_load(const char *path)
{
    int r; if (cpd_car_file(path) || vc_open()) return -1;
    cpd_err = 0; r = cpd_load(&cm, cpd_file, cpd_n); cpd_go();
    printf("our decoder on the video chip: %s%s\n", cpd_text(r), cpd_err ? " (trouble with Audi's driver)" : "");
    return r || cpd_err;
}
int cpd_car_look(void)
{
    struct cpd_look l; if (!cpd_file || vc_open()) return -1;
    cpd_err = 0; cpd_look(&cm, cpd_file, &l); cpd_go();
    printf("four words: %08x %08x %08x %08x = %s\n", l.w[0], l.w[1], l.w[2], l.w[3], l.state == 0 ? "Audi's" : l.state == 1 ? "ours" : l.state == 2 ? "MIXED" : "UNKNOWN");
    printf("memory list at %08x: first free %08x, %u pieces, largest %u, together %u of %u\n", l.table, l.head, l.pieces, l.largest, l.total, 0xb90000U);
    return l.state < 0 || cpd_err;
}
/* The chip's own registers through its second window (0x01800000 on): cache set-up, which 16 MB are cached, timer 2. Reads only. */
int cpd_car_regs(void)
{
    static const unsigned at[] = { 0x01840000, 0x01848200, 0x01848204, 0x01848208, 0x0184820c, 0x01ac0000, 0x01ac0004, 0x01ac0008 };
    static const char *const what[] = { "cache set-up (CCFG)", "80xxxxxx cached", "81xxxxxx cached", "82xxxxxx cached", "83xxxxxx cached", "timer 2 control", "timer 2 period", "timer 2 count" };
    struct pci_dev_info d; void *h; unsigned i, v[8]; char *r;
    if (vc_open()) return -1;
    memset(&d, 0, sizeof d); d.VendorId = 0x104c; d.DeviceId = 0x9065;
    if (!(h = pci_attach_device(0, PCI_SHARE | PCI_SEARCH_VENDEV, 0, &d))) return -1;
    for (i = 0; i < 8; i++) {
        unsigned o = at[i] - 0x01800000U;
        r = dev((d.CpuBaseAddress[1] & ~(uint64_t)15) + (o & ~(PAGE - 1)), PAGE, PROT_READ); if (!r) return -1;
        v[i] = *(volatile unsigned *)(r + (o & (PAGE - 1))); munmap_device_memory(r, PAGE); printf("%08x %08x %s\n", at[i], v[i], what[i]);
    }
    pci_detach_device(h); return 0;
}
int cpd_car_off(void) { int r; if (vc_open()) return -1; cpd_err = 0; r = cpd_off(&cm); cpd_go(); printf("Audi's own decoder: %s\n", r || cpd_err ? "NOT back, restart the MMI" : "back"); return r || cpd_err; }
int cpd_car_status(struct cpd_stat *s) { int r; if (!cpd_file || vc_open()) return -1; cpd_err = 0; r = cpd_status(&cm, cpd_file, s); cpd_go(); return r || cpd_err; }
