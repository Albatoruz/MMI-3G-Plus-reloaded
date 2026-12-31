/* What the USB chip (EHCI) is doing while a transfer to the phone stands: its registers and its list of queues, into the log. ONLY READS.
 * Question it answers: does the phone refuse the data (queue entry active, counted down), or does the chip not go on (entry done, the next
 * one active)? The second was seen on BMWs with the same chip, NXP ISP1562 (1131:1562). Layout: the public EHCI 1.0 specification. Own code. */
#include "cp_usb_rx.h"
#include "../cp_note.h"
#ifdef __QNX__
#include <hw/pci.h>
#include <sys/mman.h>
#include <time.h>

/* one block of main memory the chip works with; nothing else is ever touched */
static int words(uint32_t at, uint32_t *w, int n)
{
    volatile uint32_t *p; int i; uint32_t page = at & ~0xfffu;
    if (at < 0x40000000u || at >= 0x60000000u - 0x1000u || (at & 31) || (at & 0xfff) + (uint32_t)n * 4 > 0x1000) return -1;
    p = mmap_device_memory(0, 0x1000, PROT_READ | PROT_NOCACHE, 0, page);
    if (p == MAP_FAILED) return -1;
    for (i = 0; i < n; i++) w[i] = p[(at - page) / 4 + (uint32_t)i];
    munmap_device_memory((void *)p, 0x1000); return 0;
}
/* the chip's registers, or 0 (then nothing is left open); *op = where the working ones begin */
static volatile uint32_t *chip(int *h, unsigned *op)
{
    unsigned bus, fn; uint32_t cmd = 0, bar = 0; volatile uint32_t *r;
    if ((*h = pci_attach(0)) == -1) { cp_note("USB chip: no PCI"); return 0; }
    if (pci_find_device(0x1562, 0x1131, 0, &bus, &fn) != PCI_SUCCESS || pci_read_config32(bus, fn, 4, 1, &cmd) != PCI_SUCCESS
        || pci_read_config32(bus, fn, 0x10, 1, &bar) != PCI_SUCCESS || !(cmd & 2) || (bar & 1) || !(bar & ~0xfu)) { cp_note("USB chip: not the one we know"); pci_detach((unsigned)*h); return 0; }
    r = mmap_device_memory(0, 0x100, PROT_READ | PROT_NOCACHE, 0, bar & ~0xfu);
    if (r == MAP_FAILED) { cp_note("USB chip: cannot be read"); pci_detach((unsigned)*h); return 0; }
    *op = (r[0] & 0xff) / 4;
    if (*op >= 2 && *op <= 16) return r;
    cp_note("USB chip: unexpected answer %08x", (unsigned)r[0]); munmap_device_memory((void *)r, 0x100); pci_detach((unsigned)*h); return 0;
}
int cp_ehci_deaf(int ep, unsigned *left)
{
    int h, i, k, deaf = 0, n = 0, moved = 0; unsigned op, last = 0; volatile uint32_t *r = chip(&h, &op);
    if (!r) return 0;
    for (k = 0; k < 10; k++) {                             /* ten looks, about 1 ms apart: every one must show the same */
        uint32_t first = r[op + 6] & ~31u, at = first, q[12], st = 0; int found = 0; struct timespec w = { 0, 1000000 };
        for (i = 0; i < 16 && !words(at, q, 12); i++) {     /* this channel, sending, a transfer active */
            if ((int)(q[1] >> 8 & 15) == ep && !(q[6] & 0x300) && (q[6] & 0x80)) { found++; st = q[6]; }
            at = q[0] & ~31u; if (at == first || (q[0] & 1)) break;
        }
        if (found == 1) { unsigned l = st >> 16 & 0x7fff; if (n++ && l != last) moved = 1; last = l; if ((st & 0x08) && !(st & 0x40) && (st & 0xc01) != 0xc01) deaf++; }     /* c01: its last answer was "busy" */
        nanosleep(&w, 0);
    }
    munmap_device_memory((void *)r, 0x100); pci_detach((unsigned)h);
    *left = last; return n >= 8 && deaf == n && !moved;
}
void cp_ehci_look(const char *why)
{
    uint32_t first, at, q[12], t[3]; volatile uint32_t *r; int h, i; unsigned op;
    if (!(r = chip(&h, &op))) return;
    {
        first = at = r[op + 6] & ~31u;
        cp_note("USB chip (%s): command %08x status %08x frame %08x port %08x", why, (unsigned)r[op], (unsigned)r[op + 1], (unsigned)r[op + 3], (unsigned)r[op + 17]);
        for (i = 0; i < 12 && !words(at, q, 12); i++) {
            t[2] = 0; if (!(q[4] & 1)) words(q[4] & ~31u, t, 3);
            cp_note("USB chip: endpoint %u: speed %u, now %08x next %08x wait %u state %08x, next's state %08x", (unsigned)(q[1] >> 8 & 15), (unsigned)(q[1] >> 12 & 3),
                    (unsigned)q[3], (unsigned)q[4], (unsigned)(q[5] >> 1 & 15), (unsigned)q[6], (unsigned)t[2]);
            at = q[0] & ~31u; if (at == first || (q[0] & 1)) break;
        }
    }
    munmap_device_memory((void *)r, 0x100); pci_detach((unsigned)h);
}
#else
void cp_ehci_look(const char *why) { (void)why; }           /* cp_ehci_deaf on the PC: test/fake_usbd.c */
#endif
