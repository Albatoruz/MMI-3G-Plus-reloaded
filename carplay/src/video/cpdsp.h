/* Puts our decoder (cpdsp.bin, made by src/dsp/link-hook.sh) into the running video chip and points Audi's H.264 part at it.
 * Only the chip's RAM is changed: a restart of the MMI undoes it. No video may be playing meanwhile. Own code. */
#ifndef CPDSP_H
#define CPDSP_H
#include "vchip.h"
struct cpd_stat { unsigned magic, opened, calls, pictures, errors, last_error, clocks_last, clocks_most, memory, kept, pool_free, stage, cached, ccfg, csr, ier, bench[8], bytes[8], took[8], used[8], cut, repeats, onchip[2], ksum, tasks, gap[16], probe[2]; };
/* 0 = in place and compared; else nothing of Audi's program was changed: 1 bad file, 2 Audi's program is not the one we know,
 * 3 the place is in use, 4 the chip did not take it, 5 a changed word did not stay (all four are put back) */
int cpd_load(const vc_mem *m, const unsigned char *file, unsigned n);
int cpd_off(const vc_mem *m);                                /* Audi's own decoder again; 0 = ok. Our block stays, unused */
struct cpd_look { unsigned w[4], table, head, pieces, largest, total; int state; };      /* state as in words(): 0 Audi's, 1 ours, 2 mixed, -1 unknown */
void cpd_look(const vc_mem *m, const unsigned char *file, struct cpd_look *l);                 /* reads only */
int cpd_status(const vc_mem *m, const unsigned char *file, struct cpd_stat *s);
const char *cpd_text(int r);
/* tenths of a million clocks for one picture, the shown-again ones left out */
#define cpd_avg(s) ((s)->pictures ? (s)->ksum / 100 / (s)->pictures : 0)      /* repeats are not counted as pictures since they give none */
#ifndef VC_PLAN_ONLY
int cpd_car_file(const char *path); int cpd_car_look(void); int cpd_car_regs(void); int cpd_car_load(const char *path); int cpd_car_off(void); int cpd_car_status(struct cpd_stat *s);     /* cpdsp_qnx.c */
#endif
#endif
