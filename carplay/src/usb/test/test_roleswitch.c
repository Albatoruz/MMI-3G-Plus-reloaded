/* Drives the CarPlay USB bring-up against the fake stack (PC) or, cross-compiled, the real one
 * on the MMI. Prints the log and the result; exits 0 only when CarPlay mode is reached. */
#include "cp_usb.h"
#ifndef __QNX__
#include "cp_usb_mux.h"
#include "cp_usb_ncm.h"
#include <string.h>
extern int fake_selects, fake_alt, fake_iface, fake_handles, fake_stalls, fake_resets, fake_wrong;
#endif
#ifdef _WIN32
__declspec(dllimport) unsigned __stdcall timeBeginPeriod(unsigned ms);      /* else every 2 ms wait of the pretend phone takes 15 */
static void __attribute__((constructor)) fine_clock(void) { timeBeginPeriod(1); }
#endif

#include <stdio.h>
#include <stdlib.h>

static const char *name(enum cp_usb_state s)
{
    switch (s) {
    case CP_USB_IDLE: return "idle";
    case CP_USB_IPHONE_SEEN: return "iPhone seen";
    case CP_USB_SWITCH_SENT: return "switch sent";
    case CP_USB_CARPLAY_READY: return "CarPlay ready";
    default: return "error";
    }
}
static void on_log(void *ctx, const char *line) { (void)ctx; printf("  %s\n", line); }
static void on_state(void *ctx, enum cp_usb_state s) { (void)ctx; printf("  -> %s\n", name(s)); }

int main(int argc, char **argv)
{
    struct cp_usb_cb cb = { on_log, on_state };
    struct cp_usb_result r;
    struct cp_usb *u;
    enum cp_usb_state s;
    int timeout = argc > 1 ? atoi(argv[1]) : 3000;

    printf("== CarPlay USB bring-up (timeout %d ms)\n", timeout);
    u = cp_usb_open(&cb, 0);
    if (!u) {
        printf("RESULT: FAIL (USB stack did not open)\n");
        return 1;
    }
    s = cp_usb_bring_up(u, timeout, &r);
    if (s == CP_USB_CARPLAY_READY) {
        printf("  configuration %d, usbmux iface %d, net iface %d (class %02x/%02x/%02x)\n",
               r.configuration, r.usbmux_iface, r.net_iface, r.net_class, r.net_sub, r.net_proto);
#ifndef __QNX__
        {   /* both links at once over the pretend cable; the configuration must have been selected exactly once */
            struct cp_mux_io mi; struct cp_ncm_io ni; struct cp_ncm *n; int i, bad = 0, again = 0;      /* a frame given up after 1.5 s goes again, as TCP does */
            struct cp_usb_mux *m = cp_usb_open_usbmux(u, &r, &mi); struct cp_usb_ncm *un = cp_usb_open_ncm(u, &r, &ni);
            static unsigned char a[1500], b[1600];
            if (!m || !un || fake_selects != 1 || fake_alt != 1 || !r.net_note[0] || fake_iface != r.net_data || r.net_data != r.net_iface + 1 || !r.net_notify) { printf("  links: FAILED (selects %d, alt %d)\n", fake_selects, fake_alt); return 1; }
            n = cp_ncm_open(&ni);
            for (i = 0; i < 3000 && !bad; i++) {
                int len = 60 + i * 7 % 1400, got = 0, k; memset(a, i, sizeof a);
                bad |= (cp_ncm_send_frame(n, a, (size_t)len) && (++again > 3 || cp_ncm_send_frame(n, a, (size_t)len))) || cp_ncm_recv_frame(n, b, sizeof b, 1000) != len || memcmp(a, b, (size_t)len);
                { int w, cut = 0; while ((w = mi.write(mi.ctx, a + cut, cut ? 60 : 254)) == 1) if (getenv("FAKE_PICKY")) a[253]++; bad |= w; }
                while (!bad && got < 254) { k = mi.read(mi.ctx, b + got, sizeof b - (size_t)got, 1000); if (k <= 0) bad = 1; else got += k; }
                bad |= got != 254 || memcmp(a, b, 254);
            }
            printf("  both links, 3000 frames each way: %s\n", bad ? "FAILED" : "ok");
            cp_ncm_close(n); cp_usb_close_ncm(un); cp_usb_close_usbmux(m);
            if (fake_handles != 1) { printf("  handles left open: %d\n", fake_handles - 1); return 1; }
            if (getenv("FAKE_STALL")) { printf("  transfers that stood and were sent again: %d\n", fake_stalls); if (fake_stalls < 3) return 1; }
            if (getenv("FAKE_DEAF") || getenv("FAKE_PICKY")) { printf("  channel resets: %d\n", fake_resets); if (fake_resets < 3) return 1; }
            else if (fake_resets) { printf("  channel reset without a reason\n"); return 1; }
            if (fake_wrong) { printf("  a channel was reset with a transfer on it\n"); return 1; }
            if (bad) return 1;
        }
#endif
        printf("RESULT: PASS (reached CarPlay mode; live behaviour still needs the car)\n");
        cp_usb_close(u);
        return r.usbmux_iface >= 0 ? 0 : 1;
    }
    printf("RESULT: did not reach CarPlay mode (state: %s)\n", name(s));
    cp_usb_close(u);
    return 1;
}
