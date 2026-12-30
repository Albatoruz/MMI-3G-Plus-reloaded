/* lwIP NO_SYS port: the millisecond clock lwIP's timers use. Our own file. */
#include "lwip/arch.h"

#include <time.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN     /* keep winsock out so it doesn't clash with lwIP's htonl */
#include <windows.h>
u32_t sys_now(void) { return (u32_t)GetTickCount(); }
#else
u32_t sys_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u32_t)((u32_t)ts.tv_sec * 1000u + (u32_t)(ts.tv_nsec / 1000000));
}
#endif
