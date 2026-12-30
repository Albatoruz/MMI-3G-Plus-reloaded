/* Writes the film the way Audi's player gets it (Baseline header, real one beside it), then what the chip makes of it.
 *   test_dress IN.h264 DRESSED.h264 BACK.h264 */
#include "cp_dress.h"
#include "../video/cp_h264.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c, char **v)
{
    FILE *f = fopen(v[1], "rb"); unsigned char *a, *b, bad[40]; long n; int k, u, i; struct cp_h264_kind h; (void)c;
    if (!f) return 1;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); a = malloc(n); b = malloc(n + 4096); fread(a, 1, n, f); fclose(f);
    k = cp_dress(a, n, b, n + 4096); if (k <= n) { printf("RESULT: FAIL (dress %d)\n", k); return 1; }
    f = fopen(v[2], "wb"); fwrite(b, 1, k, f); fclose(f);
    /* the first header Audi's player finds: allowed profile and level, and nothing of type 7 that says High */
    cp_h264_kind_init(&h); cp_h264_look(&h, b, k); if (h.profile != 66 || h.level > 39) { printf("RESULT: FAIL (header %d %d)\n", h.profile, h.level); return 1; }
    u = cp_undress(b, k); f = fopen(v[3], "wb"); fwrite(b, 1, k, f); fclose(f);
    cp_h264_kind_init(&h); cp_h264_look(&h, b, k); if (!u || h.profile != 100) { printf("RESULT: FAIL (back %d %d)\n", u, h.profile); return 1; }
    if (cp_undress(a, n) || cp_dress(a, n, b, 20) != -1) { printf("RESULT: FAIL (untouched stream or too small a buffer)\n"); return 1; }
    for (i = 0; i < 40; i++) bad[i] = 0xff; bad[0] = bad[1] = 0; bad[2] = 1; bad[3] = 0x67; bad[4] = 100;
    if (cp_dress(bad, 40, b, 4096) != -1) { printf("RESULT: FAIL (broken header taken)\n"); return 1; }
    printf("RESULT: PASS (%d headers swapped and put back)\n", u); return 0;
}
