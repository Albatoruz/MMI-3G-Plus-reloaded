#include "cp_h264.h"

void cp_h264_kind_init(struct cp_h264_kind *k) { k->profile = k->level = k->cabac = -1; }

static int bit(const unsigned char *d, int n, int *p)
{ int v = *p < n * 8 ? d[*p >> 3] >> (7 - (*p & 7)) & 1 : 0; (*p)++; return v; }

static void skip_ue(const unsigned char *d, int n, int *p)
{ int z = 0; while (*p < n * 8 && !bit(d, n, p)) z++; *p += z; }

void cp_h264_look(struct cp_h264_kind *k, const unsigned char *b, int n)
{
    int i, p;
    for (i = 0; i + 4 < n; i++) {
        if (b[i + 2] > 1) { i += 2; continue; }
        if (b[i] || b[i + 1] || b[i + 2] != 1) continue;
        if ((b[i + 3] & 31) == 7 && i + 6 < n) { k->profile = b[i + 4]; k->level = b[i + 6]; }
        if ((b[i + 3] & 31) == 8) {            /* PPS: its number, the SPS number, then the CABAC flag */
            p = 0; skip_ue(b + i + 4, n - i - 4, &p); skip_ue(b + i + 4, n - i - 4, &p);
            k->cabac = bit(b + i + 4, n - i - 4, &p);
        }
        i += 2;
    }
}

int cp_h264_audi_ok(const struct cp_h264_kind *k)
{
    if (k->profile >= 0 && k->profile != 66) return 0;
    if (k->cabac == 1) return 0;
    return k->profile < 0 || k->cabac < 0 ? -1 : 1;
}
