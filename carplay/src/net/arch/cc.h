/*
 * lwIP compiler/architecture abstraction for our two targets: MinGW (PC tests) and SH4/QNX (the
 * MMI). Both are little-endian. Types come from <stdint.h> (lwIP's default). Our own file.
 */
#ifndef CP_LWIP_ARCH_CC_H
#define CP_LWIP_ARCH_CC_H

#include <stdio.h>
#include <stdlib.h>

/* Byte order: SH4 is built little-endian (-ml), and the PC host (x86) is little-endian too. */
#ifndef LITTLE_ENDIAN
#define LITTLE_ENDIAN 1234
#endif
#ifndef BIG_ENDIAN
#define BIG_ENDIAN 4321
#endif
#ifndef BYTE_ORDER
#define BYTE_ORDER LITTLE_ENDIAN
#endif

/* Randomness for IPv6 addresses / TCP ISN. The MMI should seed rand() from the jitter source;
 * for the host test the default seeding is fine. */
#define LWIP_RAND() ((u32_t)rand())

/* Diagnostics. */
#define LWIP_PLATFORM_DIAG(x)   do { printf x; } while (0)
#define LWIP_PLATFORM_ASSERT(x) do { printf("lwip assert: %s at %s:%d\n", x, __FILE__, __LINE__); abort(); } while (0)

#endif /* CP_LWIP_ARCH_CC_H */
