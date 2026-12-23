/* The MMI's video chip (TI DM642) at 800x480 instead of 720x576: what has to change in memory, and how.
 * Facts: docs/AUDI-MMI-TOOLS.md, checked against our own firmware with work/dsp800_check.py. Only RAM is changed.
 * vchip.c is plain C (tested on the PC with the real firmware file); vchip_qnx.c touches the hardware. */
#ifndef VCHIP_H
#define VCHIP_H
typedef struct { unsigned addr, old_v, new_v; const char *what; } vc_word;
#define VC_WORDS 19
extern const vc_word vc_dsp[VC_WORDS];
/* access to the DSP's memory; returns/sets one word */
typedef struct { unsigned (*rd)(void *u, unsigned addr); void (*wr)(void *u, unsigned addr, unsigned v); void *u; } vc_mem;
/* on: 1 = 800, 0 = back. All words are checked first: if one holds neither value, NOTHING is written and its index
 * + 1 is returned. 0 = ok, -1 = a word did not take the new value */
int vc_apply(const vc_mem *m, int on);
/* 0 = all original, 1 = all changed, 2 = mixed (still ours), -(i+1) = word i is something else */
int vc_state(const vc_mem *m);
/* io-media refuses videos wider than this 16-bit value */
#define VC_IOM_FILE  "/mnt/efs-system/sbin/io-media-nvidia"
#define VC_IOM_OFF   0x918eaU
#define VC_IOM_VADDR (0x08040000U + VC_IOM_OFF)
/* the graphics driver's capture records (devg-NVMiniRM's memory): width taken, height, width stored, height, place, pitch */
#define VC_REC_STEP 0x30
#define VC_REC_MAX 16
int vc_find_records(const unsigned char *b, unsigned n, unsigned base, unsigned *out, int max);
#endif
#ifndef VC_PLAN_ONLY
/* hardware part (vchip_qnx.c). Every call logs with printf. 0 = ok */
int vc_open(void);              /* finds the chip and Audi's programs; changes nothing */
int vc_check(void);             /* reads every place and says what it holds; changes nothing */
int vc_width_check(int on);     /* io-media: accept 800 wide videos */
int vc_dsp_on(int on);          /* the video chip's 19 words */
int vc_capture(int on);         /* the graphics driver's records: take 800 columns; repeat once a second while playing */
int vc_all_off(void);           /* everything back; 0 = all original values confirmed */
int vc_idle(void);              /* processor's idle share since the last call, percent */
#endif
