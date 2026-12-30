/* What libavc needs to know about the processor. Own plain C version: PC (gcc) and TI C64x (cl6x). */
#ifndef CP_AVC_PLATFORM_H
#define CP_AVC_PLATFORM_H
#include <stdint.h>
#define CLIP_U8(x)  CLIP3(0, 255, (x))
#define CLIP_S8(x)  CLIP3(-128, 127, (x))
#define CLIP_U10(x) CLIP3(0, 1023, (x))
#define CLIP_S10(x) CLIP3(-512, 511, (x))
#define CLIP_U11(x) CLIP3(0, 2047, (x))
#define CLIP_S11(x) CLIP3(-1024, 1023, (x))
#define CLIP_U12(x) CLIP3(0, 4095, (x))
#define CLIP_S12(x) CLIP3(-2048, 2047, (x))
#define CLIP_U16(x) CLIP3(0, 65535, (x))
#define CLIP_S16(x) CLIP3(-32768, 32767, (x))
#define SHL(x, y) ((y) < 32 ? (x) << (y) : 0)
#define SHR(x, y) ((y) < 32 ? (x) >> (y) : 0)
#define SHR_NEG(v, s) ((s) > 0 ? (v) >> (s) : (v) << -(s))
#define SHL_NEG(v, s) ((s) < 0 ? (v) >> -(s) : (v) << (s))
#define INLINE inline
#define PLD(a)
#define PREFETCH(p, t)
#define NOP(n)
#define DATA_SYNC()
#ifdef _TMS320C6X
#define ITT_BIG_ENDIAN(x) _swap4(_packlh2((x), (x)))
#define MEM_ALIGN8
#define MEM_ALIGN16
#define MEM_ALIGN32
static inline unsigned CLZ(unsigned v) { return v ? _lmbd(1, v) : 31; }
static inline unsigned CTZ(unsigned v) { return v ? _lmbd(1, _bitr(v)) : 31; }
#else
#define ITT_BIG_ENDIAN(x) __builtin_bswap32(x)
#define MEM_ALIGN8  __attribute__((aligned(8)))
#define MEM_ALIGN16 __attribute__((aligned(16)))
#define MEM_ALIGN32 __attribute__((aligned(32)))
static inline unsigned CLZ(unsigned v) { return v ? (unsigned)__builtin_clz(v) : 31; }
static inline unsigned CTZ(unsigned v) { return v ? (unsigned)__builtin_ctz(v) : 31; }
#endif
#endif
