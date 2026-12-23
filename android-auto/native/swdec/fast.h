/* aa-carplay addition to h264bsd: unchanged macroblocks (P_Skip, zero motion, reference 0) are neither copied nor
 * filtered when the target buffer already holds the same pixels. Every macroblock of every picture buffer has a
 * content number; equal numbers = equal pixels. The output stays bit exact. The numbers also tell the display code
 * which macroblocks changed since the picture it showed last. One decoder instance per process. */
#ifndef FAST_H
#define FAST_H
#include "basetype.h"
void fast_reset(void);                               /* buffers were (re)allocated or freed */
u32 *fast_map(const u8 *data, u32 mbs);              /* content numbers of the picture buffer at data */
u32 fast_new(void);                                  /* a number never used before */
extern u32 fast_static, fast_copied;                 /* statistics */
/* fetch a cache line ahead of time; harmless on any address */
#ifdef __SH4__
#define PREF(p) __asm__ __volatile__("pref @%0" : : "r"(p))
#else
#define PREF(p) ((void)0)
#endif
#endif
