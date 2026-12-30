/* The three helpers the copied Android Auto files (chipctl.c, proc.c) expect from Android Auto's aa.h.
 * Our own small stand-in, so those files stay unchanged. Bodies: cp_video_car.c. */
#ifndef AA_H
#define AA_H
#include <stddef.h>
#include <stdint.h>
void aa_log(const char *fmt, ...);
double aa_uptime(void);
uint64_t aa_mono_us(void);
#endif
