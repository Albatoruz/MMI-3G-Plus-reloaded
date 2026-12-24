/* PC (Windows) USB transport with libusb-1.0, loaded at run time from libusb-1.0.dll (no headers needed).
 * Same steps as pc/transport_usb.py and the car's usb_qnx.c: AOA switch (51/52/53), accessory 18d1:2d00/2d01,
 * bulk pipes. Only devices with an Android ADB interface (ff/42/01) get the AOA requests. */
#ifdef _WIN32
#include <windows.h>
#endif
#include <stdio.h>
#include <string.h>
#include "aa.h"

typedef struct libusb_context libusb_context;
typedef struct libusb_device libusb_device;
typedef struct libusb_device_handle libusb_device_handle;
struct libusb_device_descriptor {
    uint8_t bLength, bDescriptorType; uint16_t bcdUSB;
    uint8_t bDeviceClass, bDeviceSubClass, bDeviceProtocol, bMaxPacketSize0;
    uint16_t idVendor, idProduct, bcdDevice;
    uint8_t iManufacturer, iProduct, iSerialNumber, bNumConfigurations;
};
enum { LIBUSB_ERROR_TIMEOUT = -7, LIBUSB_ERROR_NO_DEVICE = -4 };

static int (*u_init)(libusb_context **);
static long (*u_get_list)(libusb_context *, libusb_device ***);
static void (*u_free_list)(libusb_device **, int);
static int (*u_get_desc)(libusb_device *, struct libusb_device_descriptor *);
static int (*u_open)(libusb_device *, libusb_device_handle **);
static void (*u_close)(libusb_device_handle *);
static int (*u_ctrl)(libusb_device_handle *, uint8_t, uint8_t, uint16_t, uint16_t, unsigned char *, uint16_t, unsigned);
static int (*u_claim)(libusb_device_handle *, int);
static int (*u_release)(libusb_device_handle *, int);
static int (*u_bulk)(libusb_device_handle *, unsigned char, unsigned char *, int, int *, unsigned);
static int (*u_reset)(libusb_device_handle *);
static const char *(*u_errname)(int);

static libusb_context *ctx;
static libusb_device_handle *acc;
static unsigned char ep_in, ep_out;

static int load(void)
{
#ifdef _WIN32
    HMODULE h;
    if (u_init) return 0;
    h = LoadLibraryA("libusb-1.0.dll");
    if (!h) { aa_log("USB: libusb-1.0.dll not found next to aa-hu.exe"); return -1; }
#define L(v, n) do { FARPROC f_ = GetProcAddress(h, n); if (!f_) { aa_log("USB: %s missing", n); return -1; } \
                         memcpy(&v, &f_, sizeof f_); } while (0)
    L(u_init, "libusb_init"); L(u_get_list, "libusb_get_device_list"); L(u_free_list, "libusb_free_device_list");
    L(u_get_desc, "libusb_get_device_descriptor"); L(u_open, "libusb_open"); L(u_close, "libusb_close");
    L(u_ctrl, "libusb_control_transfer"); L(u_claim, "libusb_claim_interface");
    L(u_release, "libusb_release_interface"); L(u_bulk, "libusb_bulk_transfer"); L(u_reset, "libusb_reset_device");
    L(u_errname, "libusb_error_name");
#undef L
    return u_init(&ctx);
#else
    return -1;
#endif
}

/* raw configuration descriptor via GET_DESCRIPTOR; returns length or <0 */
static int config_desc(libusb_device_handle *h, unsigned char *buf, int cap)
{
    int r = u_ctrl(h, 0x80, 6, 0x0200, 0, buf, (uint16_t)cap, 1000);
    return r;
}

static int has_adb(libusb_device_handle *h)
{
    unsigned char b[1024]; int n = config_desc(h, b, sizeof b), i;
    for (i = 0; i + 8 < n && b[i] >= 2; i += b[i])
        if (b[i + 1] == 4 && b[i + 5] == 0xff && b[i + 6] == 0x42 && b[i + 7] == 0x01) return 1;
    return 0;
}

static int find_bulk(libusb_device_handle *h)
{
    unsigned char b[1024]; int n = config_desc(h, b, sizeof b), i, in_if0 = 0;
    ep_in = ep_out = 0;
    for (i = 0; i + 2 < n && b[i] >= 2; i += b[i]) {
        if (b[i + 1] == 4) in_if0 = (b[i + 2] == 0);
        if (b[i + 1] == 5 && in_if0 && (b[i + 3] & 3) == 2) {
            if (b[i + 2] & 0x80) { if (!ep_in) ep_in = b[i + 2]; } else if (!ep_out) ep_out = b[i + 2];
        }
    }
    return ep_in && ep_out;
}

static libusb_device_handle *open_vidpid(int vid, int pid_a, int pid_b, int *pid_out)
{
    libusb_device **list; long n, i; libusb_device_handle *h = 0;
    n = u_get_list(ctx, &list);
    for (i = 0; i < n && !h; ++i) {
        struct libusb_device_descriptor d;
        if (u_get_desc(list[i], &d)) continue;
        if (d.idVendor == vid && (d.idProduct == pid_a || d.idProduct == pid_b)) {
            if (u_open(list[i], &h)) h = 0; else if (pid_out) *pid_out = d.idProduct;
        }
    }
    u_free_list(list, 1);
    return h;
}

/* send the AOA identity + START to one opened device; returns protocol (>0) or <0 */
static int aoa_switch(libusb_device_handle *h)
{
    static const char *ids[6] = {"Android", "Android Auto", "Android Auto", "2.0.1",
                                 "https://www.android.com/auto/", "HU-MMI3G-PC01"};
    unsigned char v[2] = {0, 0}; int r, i;
    r = u_ctrl(h, 0xc0, 51, 0, 0, v, 2, 1000);
    if (r != 2 || (v[0] | (v[1] << 8)) < 1) return -1;
    for (i = 0; i < 6; ++i) u_ctrl(h, 0x40, 52, 0, (uint16_t)i, (unsigned char *)ids[i], (uint16_t)(strlen(ids[i]) + 1), 1000);
    u_ctrl(h, 0x40, 53, 0, 0, 0, 0, 1000);
    return v[0] | (v[1] << 8);
}

static int switch_phone(void)
{
    libusb_device **list; long n, i; int done = 0;
    n = u_get_list(ctx, &list);
    for (i = 0; i < n && !done; ++i) {
        struct libusb_device_descriptor d; libusb_device_handle *h;
        if (u_get_desc(list[i], &d) || (d.idVendor == 0x18d1 && (d.idProduct == 0x2d00 || d.idProduct == 0x2d01))) continue;
        if (u_open(list[i], &h)) continue;
        if (has_adb(h)) {
            int p = aoa_switch(h);
            aa_log("USB: %04x:%04x AOA protocol %d%s", d.idVendor, d.idProduct, p, p > 0 ? ", START sent" : "");
            done = p > 0;
        }
        u_close(h);
    }
    u_free_list(list, 1);
    return done;
}

int aa_usb_state(void)
{
    libusb_device **list; long n, i; int st = 0;
    if (load()) return 0;
    n = u_get_list(ctx, &list);
    for (i = 0; i < n; ++i) {
        struct libusb_device_descriptor d; libusb_device_handle *h;
        if (u_get_desc(list[i], &d)) continue;
        if (d.idVendor == 0x18d1 && (d.idProduct == 0x2d00 || d.idProduct == 0x2d01)) { st = 'a'; break; }
        if (!st && !u_open(list[i], &h)) { if (has_adb(h)) st = 'n'; u_close(h); }
    }
    u_free_list(list, 1);
    return st;
}

static int t_send(void *c, const unsigned char *b, int n)
{
    int done = 0, r;
    (void)c;
    r = u_bulk(acc, ep_out, (unsigned char *)b, n, &done, 2000);
    if (r) { aa_log("USB bulk out: %s", u_errname(r)); return -1; }
    return done;
}

static int t_recv(void *c, unsigned char *b, int n, int timeout_ms)
{
    int got = 0, r;
    (void)c;
    if (n > 16384) n = 16384;
    r = u_bulk(acc, ep_in, b, n, &got, (unsigned)(timeout_ms > 0 ? timeout_ms : 1));
    if (r == 0 || (r == LIBUSB_ERROR_TIMEOUT)) return got;
    aa_log("USB bulk in: %s", u_errname(r));
    return -1;
}

static void t_close(void *c)
{
    (void)c;
    if (acc) { u_release(acc, 0); u_close(acc); acc = 0; }
}

int aa_usb_open(aa_transport_t *t, int wait_s)
{
    double end;
    int pid = 0, switched = 0;
    if (load()) return -1;
    acc = open_vidpid(0x18d1, 0x2d00, 0x2d01, &pid);
    if (acc) {
        /* left over in accessory mode from an earlier session: send AOA START again (the CIC's
         * car finding), then give the phone time to restart its accessory handling */
        int p = aoa_switch(acc);
        aa_log("USB: phone already in accessory mode: AOA restart sent (protocol %d), waiting 8 s", p);
        u_close(acc); acc = 0;
        aa_nap(8);
        switched = 1;
    }
    end = aa_uptime() + wait_s;
    {   double next_note = aa_uptime() + 10;
        while (aa_uptime() < end) {
            acc = open_vidpid(0x18d1, 0x2d00, 0x2d01, &pid);
            if (acc) break;
            if (aa_wifi_try(t) == 0) return 0;          /* --wifi-too: the phone called over Wi-Fi meanwhile */
            if (!switched) switched = switch_phone();
            if (aa_uptime() > next_note) {
                aa_log("USB: waiting: %s", switched ? "phone switching to accessory mode..."
                                                    : "no Android phone with USB debugging found yet");
                next_note = aa_uptime() + 10;
            }
            if (aa_nap(0.3)) return -1;
        }
    }
    if (!acc) { aa_log("USB: no accessory within %d s", wait_s); return -1; }
    {   /* Windows may still be setting up the freshly enumerated accessory: retry for ~5 s */
        int tries, ok = 0, rc = 0, bulk = 0;
        for (tries = 0; tries < 25 && !ok; ++tries) {
            if (tries) {
                u_close(acc); acc = 0; Sleep(200);
                acc = open_vidpid(0x18d1, 0x2d00, 0x2d01, &pid);
                if (!acc) continue;
            }
            bulk = find_bulk(acc);
            rc = bulk ? u_claim(acc, 0) : -99;
            ok = bulk && rc == 0;
        }
        if (!ok) {
            aa_log("USB: accessory 18d1:%04x not usable: bulk endpoints %s, claim %s (WinUSB driver + "
                   "DeviceInterfaceGUIDs on 'Android Accessory Interface'?)", pid, bulk ? "found" : "NOT found",
                   rc == -99 ? "not tried" : u_errname(rc));
            if (acc) u_close(acc);
            acc = 0; return -2;
        }
        if (tries > 1) aa_log("USB: accessory usable after %d tries", tries);
    }
    aa_log("USB: accessory 18d1:%04x, bulk in 0x%02x / out 0x%02x", pid, ep_in, ep_out);
    t->ctx = 0; t->send = t_send; t->recv = t_recv; t->close = t_close;
    return 0;
}
