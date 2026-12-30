/* Runs our decoder inside c64sim: film at 0x86000000 (length first), a mailbox at 0x87ff0000. */
#include "cp_avc.h"
#define B ((const unsigned char *)0x86000004)
int main(void)
{
    volatile unsigned *m = (volatile unsigned *)0x87ff0000; int n = *(volatile int *)0x86000000, i, a = 0, slice = 0; struct cp_avc_pic p; struct cp_avc *d = cp_avc_open(800, 480);
    if (!d) { m[1] = 0xbad; m[0] = 4; m[0] = 3; }
    for (i = 0; i <= n; i++) {
        int st = i + 3 < n && !B[i] && !B[i + 1] && B[i + 2] == 1, ty = st ? B[i + 3] & 31 : 0;
        if (i == n || (st && slice && (ty != 1 && ty != 5 ? 1 : B[i + 4] & 0x80))) {
            int k; m[0] = 1; k = cp_avc_decode(d, B + a, i - a, &p);
            if (k < 0) { m[1] = cp_avc_error(d); m[0] = 4; }
            if (k == 1) { m[1] = (unsigned)p.y; m[2] = (unsigned)p.u; m[3] = (unsigned)p.v; m[4] = p.w; m[5] = p.h; m[6] = p.ystride; m[7] = p.cstride; m[8] = cp_avc_memory(d); m[0] = 2; }
            a = i; slice = 0;
        }
        if (st) { if (ty == 1 || ty == 5) slice = 1; i += 2; }
    }
    m[0] = 3; for (;;) ;
}
