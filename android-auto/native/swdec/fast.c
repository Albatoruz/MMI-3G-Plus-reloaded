#include <stdlib.h>
#include "fast.h"
#define NB 24
static struct { const u8 *data; u32 *v, n; } T[NB];
static u32 next_no = 1;
u32 fast_static, fast_copied;
u32 fast_new(void) { return next_no++; }
void fast_reset(void)
{
    int i;
    for (i = 0; i < NB; i++) { free(T[i].v); T[i].v = 0; T[i].data = 0; T[i].n = 0; }
}
u32 *fast_map(const u8 *data, u32 mbs)
{
    int i, e = -1; u32 k;
    for (i = 0; i < NB; i++) {
        if (T[i].data == data && T[i].n == mbs) return T[i].v;
        if (!T[i].v && e < 0) e = i;
    }
    if (e < 0) { fast_reset(); e = 0; }
    T[e].v = malloc(mbs * sizeof(u32));
    if (!T[e].v) return 0;
    T[e].data = data; T[e].n = mbs;
    for (k = 0; k < mbs; k++) T[e].v[k] = fast_new();
    return T[e].v;
}
