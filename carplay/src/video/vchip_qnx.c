/* See vchip.h. Own code; the facts come from the notes listed in docs/AUDI-MMI-TOOLS.md.
 * Rules: read and compare before every write, never read RAM through the cache (that froze another unit),
 * Audi's DSP driver stands still only for the few words, with all signals held back meanwhile. */
#include <devctl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <hw/pci.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/procfs.h>
#include "vchip.h"

#define PAGE 4096U
#define DSP_PAGE_REG 0x41fff8U          /* in the chip's register window: which 4 MB we see */
static volatile unsigned *pagereg; static volatile unsigned char *win; static void *pcih; static int pcifd = -1;
static int p_nvts = -1, p_iom = -1, p_rm = -1;
static off64_t iom_phys = -1; static unsigned recs[VC_REC_MAX]; static int nrec;

static int pid_of(const char *name)
{
    DIR *d = opendir("/proc"); struct dirent *e; int found = -1;
    while (d && (e = readdir(d))) {
        struct { procfs_debuginfo i; char more[512]; } b; char p[64], *s; int fd, pid = atoi(e->d_name);
        if (pid <= 1) continue;
        snprintf(p, sizeof p, "/proc/%d/as", pid);
        if ((fd = open(p, O_RDONLY)) < 0) continue;
        memset(&b, 0, sizeof b);
        if (devctl(fd, DCMD_PROC_MAPDEBUG_BASE, &b, sizeof b, 0) == EOK) {
            s = strrchr(b.i.path, '/'); s = s ? s + 1 : b.i.path;
            if (!strcmp(s, name)) { if (found > 0) { printf("%s runs twice\n", name); found = -2; } else if (found == -1) found = pid; }
        }
        close(fd);
    }
    if (d) closedir(d);
    printf("%-18s %s %d\n", name, found > 0 ? "pid" : "NOT FOUND", found);
    return found;
}
static int as_io(int pid, unsigned at, void *b, int n, int wr)
{
    char p[64]; int fd, r;
    snprintf(p, sizeof p, "/proc/%d/as", pid);
    if ((fd = open(p, wr ? O_RDWR : O_RDONLY)) < 0) return -1;
    r = lseek64(fd, (off64_t)at, SEEK_SET) == -1 ? -1 : wr ? write(fd, b, n) : read(fd, b, n);
    close(fd);
    return r == n ? 0 : -1;
}
static void *dev(uint64_t at, unsigned n, int prot)
{
    void *p = mmap_device_memory(0, n, prot | PROT_NOCACHE, 0, at);
    return p == MAP_FAILED ? 0 : p;
}

int vc_open(void)
{
    struct pci_dev_info d;
    if (win) return 0;
    ThreadCtl(_NTO_TCTL_IO, 0);
    p_nvts = pid_of("devg-NVTS"); p_iom = pid_of("io-media-nvidia"); p_rm = pid_of("devg-NVMiniRM");
    if (p_nvts <= 0 || p_iom <= 0 || p_rm <= 0) return -1;
    if ((pcifd = pci_attach(0)) < 0) { printf("PCI server: %s\n", strerror(errno)); return -1; }
    memset(&d, 0, sizeof d); d.VendorId = 0x104c; d.DeviceId = 0x9065;
    pcih = pci_attach_device(0, PCI_SHARE | PCI_SEARCH_VENDEV, 0, &d);
    if (!pcih) { printf("video chip not found: %s\n", strerror(errno)); return -1; }
    printf("video chip at %08" PRIx64 " (%x bytes) and %08" PRIx64 " (%x bytes)\n", d.CpuBaseAddress[0], d.BaseAddressSize[0], d.CpuBaseAddress[1], d.BaseAddressSize[1]);
    if (d.BaseAddressSize[0] < 0x400000 || d.BaseAddressSize[1] < DSP_PAGE_REG + 8) { printf("unexpected window sizes\n"); return -1; }
    { char *r = dev((d.CpuBaseAddress[1] & ~(uint64_t)15) + (DSP_PAGE_REG & ~(PAGE - 1)), PAGE, PROT_READ | PROT_WRITE);
      if (!r) { printf("chip registers: %s\n", strerror(errno)); return -1; }
      pagereg = (volatile unsigned *)(r + (DSP_PAGE_REG & (PAGE - 1))); }
    win = dev(d.CpuBaseAddress[0] & ~(uint64_t)15, 0x400000, PROT_READ | PROT_WRITE);
    if (!win) { printf("chip memory: %s\n", strerror(errno)); return -1; }
    return 0;
}

/* ---- the video chip ---- */
static volatile unsigned *dsp_at(unsigned a)
{
    volatile unsigned dummy;
    *pagereg = (a >> 22) & 0x3ff; dummy = *pagereg; (void)dummy;
    return (volatile unsigned *)(win + (a & 0x3fffff));
}
static unsigned d_rd(void *u, unsigned a) { (void)u; return *dsp_at(a); }
static void d_wr(void *u, unsigned a, unsigned v) { (void)u; *dsp_at(a) = v; }
static const vc_mem dm = { d_rd, d_wr, 0 };
/* what: 0/1 = set, 2 = state only. Result of vc_apply or vc_state */
static int dsp_do(int what, unsigned *vals)
{
    sigset_t all, was; unsigned keep, i; int r; uint64_t t0, t1;
    sigfillset(&all); sigprocmask(SIG_BLOCK, &all, &was);
    if (kill(p_nvts, SIGSTOP)) { r = errno; sigprocmask(SIG_SETMASK, &was, 0); printf("cannot pause devg-NVTS: %s\n", strerror(r)); return 999; }
    t0 = ClockCycles(); keep = *pagereg;
    r = what == 2 ? vc_state(&dm) : vc_apply(&dm, what);
    for (i = 0; vals && i < VC_WORDS; i++) vals[i] = d_rd(0, vc_dsp[i].addr);
    *pagereg = keep; i = *pagereg != keep; t1 = ClockCycles();
    kill(p_nvts, SIGCONT);
    sigprocmask(SIG_SETMASK, &was, 0);
    printf("(devg-NVTS paused for %u us)\n", (unsigned)((t1 - t0) * 1000000 / SYSPAGE_ENTRY(qtime)->cycles_per_sec));
    if (i) { printf("the chip's page register did not go back\n"); return 998; }
    return r;
}
int vc_dsp_on(int on)
{
    int r = dsp_do(on ? 1 : 0, 0);
    if (r > 0 && r <= VC_WORDS) printf("video chip: \"%s\" holds a foreign value, NOTHING changed\n", vc_dsp[r - 1].what);
    else printf("video chip %s: %s\n", on ? "to 800" : "back", r ? "FAILED" : "ok");
    return r;
}

/* ---- io-media's width check: one 16-bit number in its program code, one copy in RAM ---- */
static int iom_find(void)
{
    static unsigned char f[PAGE]; unsigned pg = VC_IOM_OFF & ~(PAGE - 1); int fd, same; void *m; const void *u; size_t c = 0; unsigned short w; off64_t ph = -1;
    if (iom_phys != -1) return 0;
    fd = open(VC_IOM_FILE, O_RDONLY);
    if (fd < 0 || lseek(fd, pg, SEEK_SET) == -1 || read(fd, f, PAGE) != (int)PAGE) { printf("cannot read %s\n", VC_IOM_FILE); if (fd >= 0) close(fd); return -1; }
    memcpy(&w, f + (VC_IOM_OFF - pg), 2);
    if (w != 720) { printf("io-media's file holds %u instead of 720\n", w); close(fd); return -1; }
    m = mmap(0, PAGE, PROT_READ, MAP_SHARED, fd, pg); close(fd);
    if (m == MAP_FAILED) { printf("map io-media: %s\n", strerror(errno)); return -1; }
    { volatile unsigned char t = *(volatile unsigned char *)m; (void)t; }
    if (mem_offset64(m, NOFD, PAGE, &ph, &c) == -1 || c < PAGE || (ph & (PAGE - 1))) { printf("io-media's place in RAM: %s\n", strerror(errno)); munmap(m, PAGE); return -1; }
    munmap(m, PAGE);
    if (!((ph >= 0x08000000 && ph < 0x10000000) || (ph >= 0x40000000 && ph < 0x48000000) || (ph >= 0x50000000 && ph < 0x5dc00000))) { printf("io-media's place is outside RAM\n"); return -1; }
    u = dev(ph, PAGE, PROT_READ);
    if (!u) return -1;
    { static unsigned char now[PAGE]; unsigned i, o = VC_IOM_OFF - pg;
      for (i = 0; i < PAGE; i += 4) *(unsigned *)(now + i) = ((const volatile unsigned *)u)[i / 4];
      memcpy(&w, now + o, 2); if (w == 800) memcpy(now + o, f + o, 2);          /* left on by an earlier run */
      same = !memcmp(now, f, PAGE); }
    munmap_device_memory((void *)u, PAGE);
    if (!same) { printf("RAM differs from io-media's file\n"); return -1; }
    iom_phys = ph;
    return 0;
}
static int iom_now(void) { unsigned short w = 0; return as_io(p_iom, VC_IOM_VADDR, &w, 2, 0) ? -1 : w; }
int vc_width_check(int on)
{
    static unsigned char flush[262144]; volatile unsigned char *p; volatile unsigned short *w; unsigned i, s = 0; int want = on ? 800 : 720, now;
    if (iom_find()) return -1;
    p = dev(iom_phys, PAGE, PROT_READ | PROT_WRITE);
    if (!p) return -1;
    w = (volatile unsigned short *)(p + (VC_IOM_OFF & (PAGE - 1)));
    if (*w != 720 && *w != 800) { printf("width check holds %u: not touched\n", *w); munmap_device_memory((void *)p, PAGE); return -1; }
    *w = (unsigned short)want; s = *w; munmap_device_memory((void *)p, PAGE);
    for (i = 0; i < sizeof flush; i += 32) s += *(volatile unsigned char *)(flush + i);   /* old copy out of the cache */
    now = iom_now();
    printf("io-media's width check: %d%s\n", now, now == want ? " ok" : " FAILED");
    return now == want ? 0 : -1;
}

/* ---- the graphics driver's capture records ---- */
static int rec_find(void)
{
    char p[64]; static procfs_mapinfo mi[1024]; int fd, n = 0, i; 
    snprintf(p, sizeof p, "/proc/%d/as", p_rm);
    if ((fd = open(p, O_RDONLY)) < 0) return -1;
    if (devctl(fd, DCMD_PROC_MAPINFO, mi, sizeof mi, &n) != EOK || n > 1024) { close(fd); printf("cannot list devg-NVMiniRM's memory\n"); return -1; }
    nrec = 0;
    for (i = 0; i < n && nrec <= VC_REC_MAX; i++) {
        unsigned char *b; unsigned sz = (unsigned)mi[i].size;
        if ((mi[i].flags & MAP_TYPE) != MAP_PRIVATE || !(mi[i].flags & PROT_WRITE) || (mi[i].flags & MAP_PHYS) || !sz || sz > 16u << 20) continue;
        if (!(b = malloc(sz))) continue;
        if (lseek64(fd, mi[i].vaddr, SEEK_SET) != -1 && read(fd, b, sz) == (int)sz)
            nrec += vc_find_records(b, sz, (unsigned)mi[i].vaddr, recs + (nrec < VC_REC_MAX ? nrec : 0), nrec < VC_REC_MAX ? VC_REC_MAX - nrec : 0);
        free(b);
    }
    close(fd);
    if (nrec > VC_REC_MAX) { printf("%d capture records: too many to be sure, not touched\n", nrec); nrec = 0; return -1; }
    return nrec;
}
int vc_capture(int on)
{
    static int said; int i, set = 0, bad = 0; unsigned w, from = on ? 720 : 800, to = on ? 800 : 720;
    if (nrec <= 0 && rec_find() <= 0) { if (on) printf("no capture record found\n"); return on ? -1 : 0; }
    for (i = 0; i < nrec; i++) {
        if (as_io(p_rm, recs[i], &w, 4, 0)) { bad++; continue; }
        if (w != from) { if (w != to) bad++; continue; }
        if (as_io(p_rm, recs[i], &to, 4, 1) || as_io(p_rm, recs[i], &w, 4, 0) || w != to) bad++; else set++;
    }
    if ((set && said++ < 40) || bad) printf("capture width %u: %d of %d records set%s\n", to, set, nrec, bad ? ", some FAILED" : "");
    return bad ? -1 : 0;
}

int vc_check(void)
{
    unsigned v[VC_WORDS]; int i, s, bad = 0;
    s = dsp_do(2, v);
    for (i = 0; i < VC_WORDS; i++) printf("  %08x %08x %s %s\n", vc_dsp[i].addr, v[i], v[i] == vc_dsp[i].old_v ? "original" : v[i] == vc_dsp[i].new_v ? "800" : "UNKNOWN", vc_dsp[i].what);
    if (s < 0 || s > 2) bad = 1;
    if (iom_find()) bad = 1; else printf("io-media's width check at %08" PRIx64 ": %d\n", (uint64_t)iom_phys, iom_now());
    i = rec_find(); printf("capture records: %d%s\n", i, i > 0 ? "" : " (normal before the first video)");
    for (s = 0; s < i; s++) { unsigned w[6]; if (!as_io(p_rm, recs[s], w, sizeof w, 0)) printf("  %08x: %u x %u -> %u x %u, place %x, line %x\n", recs[s], w[0], w[1], w[2], w[3], w[4], w[5]); }
    nrec = 0;
    printf("check: %s\n", bad ? "NOT usable" : "usable");
    return bad;
}
int vc_all_off(void)
{
    int a = vc_capture(0), b = vc_dsp_on(0), c = vc_width_check(0);
    printf(a || b || c ? "NOT everything is back: restart the MMI\n" : "everything is back to Audi's values\n");
    return a || b || c;
}
int vc_idle(void)
{
    static uint64_t li, lt; struct timespec t; uint64_t i = 0, n; int r;
    clockid_t c = ClockId(1, 1);
    if (c == -1 || ClockTime(c, 0, &i) == -1) return -1;
    clock_gettime(CLOCK_MONOTONIC, &t); n = (uint64_t)t.tv_sec * 1000000000ULL + t.tv_nsec;
    r = lt && n > lt ? (int)((i - li) * 100 / (n - lt)) : -1; li = i; lt = n;
    return r;
}
