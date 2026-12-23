/* PC stand-in for livefile_qnx.c: counts what aareplay sends, checks each piece is one whole frame */
#include <stdio.h>
#include "../livefile.h"
static int n, bad, keys, bytes;
int livefile_start(const char *p, int w, int h, int f, int l, void (*log)(const char *, ...)) { (void)p; (void)w; (void)h; (void)f; (void)l; (void)log; return 0; }
void livefile_push(const unsigned char *d, int k) { int i, v = 0; if (d[0] || d[1] || (d[2] != 1 && (d[2] || d[3] != 1))) bad++;
    for (i = 0; i + 3 < k; i++) if (!d[i] && !d[i+1] && d[i+2] == 1) { int t = d[i+3] & 31; if (t == 1 || t == 5) v++; if (t == 5) keys++; } if (v != 1) bad++; n++; bytes += k; }
int livefile_want_key(void) { return 0; }
void livefile_stop(void) { printf("pieces %d, bytes %d, bad %d, key frames %d\n", n, bytes, bad, keys); }
