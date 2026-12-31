/* memset for the video chip, instead of TI's: a moving map asks 18000 times a picture for 4 to 64 bytes, from code that runs in the
 * memory on the chip. This one lies there too (hot.txt). Own code. */
#include <string.h>
void *memset(void *p, int c, size_t n)
{
    unsigned char *d = p, *e = d + n; unsigned v = _pack2(_packl4(0, 0) | (c & 255), c & 255); double w; v |= v << 8; w = _itod(v, v);
    if (n >= 8) {      /* the last eight bytes on their own, they may lie over the ones before */
        int k = (int)(n - 1) >> 3; _memd8(e - 8) = w;
        do { _memd8(d) = w; d += 8; } while (--k > 0);
    } else if (n >= 4) { _mem4(d) = v; _mem4(e - 4) = v; }
    else while (d < e) *d++ = c;
    return p;
}
