/* Minimal protobuf writer/reader (varints, length-delimited fields). */
#include <string.h>
#include "aa.h"

void pb_init(pb_t *p) { p->n = 0; }

void pb_var(pb_t *p, uint64_t v)
{
    do {
        unsigned char c = (unsigned char)(v & 0x7f);
        v >>= 7;
        if (p->n < sizeof p->b) p->b[p->n++] = (unsigned char)(c | (v ? 0x80 : 0));
    } while (v);
}

void pb_u(pb_t *p, int field, uint64_t v) { pb_var(p, (uint64_t)field << 3); pb_var(p, v); }

/* int32: negative values are sign-extended to 64 bits (10-byte varint) */
void pb_s32(pb_t *p, int field, int32_t v) { pb_u(p, field, (uint64_t)(int64_t)v); }

void pb_bytes(pb_t *p, int field, const void *d, size_t n)
{
    pb_var(p, ((uint64_t)field << 3) | 2);
    pb_var(p, n);
    if (p->n + n <= sizeof p->b) { memcpy(p->b + p->n, d, n); p->n += n; }
}

void pb_str(pb_t *p, int field, const char *s) { pb_bytes(p, field, s, strlen(s)); }
void pb_msg(pb_t *p, int field, const pb_t *m) { pb_bytes(p, field, m->b, m->n); }

static int rd_var(const unsigned char *d, size_t n, size_t *i, uint64_t *v)
{
    int shift = 0;
    *v = 0;
    while (*i < n && shift < 64) {
        unsigned char c = d[(*i)++];
        *v |= (uint64_t)(c & 0x7f) << shift;
        shift += 7;
        if (!(c & 0x80)) return 1;
    }
    return 0;
}

int pb_get_u(const unsigned char *d, size_t n, int field, uint64_t *out)
{
    size_t i = 0;
    uint64_t key, v;
    while (i < n) {
        if (!rd_var(d, n, &i, &key)) return 0;
        switch ((int)(key & 7)) {
        case 0:
            if (!rd_var(d, n, &i, &v)) return 0;
            if ((int)(key >> 3) == field) { *out = v; return 1; }
            break;
        case 2:
            if (!rd_var(d, n, &i, &v) || v > n - i) return 0;
            i += (size_t)v;
            break;
        case 1: i += 8; break;
        case 5: i += 4; break;
        default: return 0;
        }
    }
    return 0;
}
