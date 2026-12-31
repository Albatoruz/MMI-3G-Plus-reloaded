/* The live film with a player slower than the film (the video chip shows 22 to 26 pictures a second, the film has 30), as in test12:
 * it must never fall so far behind that its place is gone, and a new picture must not wait long.   test_slow FILM.h264 */
#include "avilive.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void lg(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
int main(int c, char **v)
{
    static unsigned char buf[81920]; FILE *f; unsigned char *b; long n, i = 0, k, off = 0, all = 0, gone = 0, most = 0, keys = 0; long long now = 0, rd = 0, ph = 0; avilive_t *a; int pics = 0, ok; char s[300];
    if (c < 2 || !(f = fopen(v[1], "rb"))) return 2;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc(n); if (fread(b, 1, n, f) != (size_t)n) return 2;
    a = avilive_new(800, 480, 30, 4, lg); avilive_format(a, AVILIVE_MP4R, 0); avilive_push(a, b, 60000 < n ? 60000 : n);
    if (!avilive_ready(a)) { printf("RESULT: FAIL (no index)\n"); return 1; }
    avilive_restart(a, 0);
    for (now = 0; now < 300000000LL; now += 5000) {                              /* five minutes */
        if (now >= ph) {                                                         /* the phone: 25 a second, two seconds in seven */
            if (avilive_want_key(a)) { i = 0; keys++; }
            if (now / 1000000 % 7 < 2) { int sl = 0; k = i; for (;;) { int st = i + 4 < n && !b[i] && !b[i + 1] && b[i + 2] == 1, t = st ? b[i + 3] & 31 : 0; if (i + 4 >= n) { i = 0; break; } if (st && sl && ((t != 1 && t != 5) || b[i + 4] & 0x80)) break; if (st) { sl |= t == 1 || t == 5; i += 3; } else i++; } if (i > k) { avilive_push(a, b + k, (int)(i - k)); pics++; } }
            ph += 40000;
        }
        avilive_tick(a, now);
        if (now >= rd) { long r = avilive_read(a, off, buf, 65536); if (r > 0) { off += r; all += r / 1024; rd = now + (long long)r * 1000000 / 81920 / 22; if (off > 64L * 16 * 81920 + 1000000) off -= 64L * 16 * 81920; /* the index sends the player round and round */ } else if (r == AVILIVE_GONE) { gone++; break; } }
        { long fr = 0; avilive_stats(a, s, sizeof s); fr = atol(s); if (fr - all / 80 > most) most = fr - all / 80; }
    }
    printf("  %d pictures from the phone, asked for a key picture %ld times; the player was at most %ld pictures behind; %s\n", pics, keys, most, s);
    ok = !gone && most <= 10 && now >= 300000000LL && strstr(s, "errors 0"); if (gone) printf("  the player's place was gone after %lld s\n", now / 1000000);
    printf("RESULT: %s\n", ok ? "PASS" : "FAIL"); return !ok;
}
