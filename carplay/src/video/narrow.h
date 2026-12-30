/* Narrows an H.264 Baseline (CAVLC) stream without decoding it: keeps the top-left out_w x out_h pixels.
 * See narrow.c. */
#ifndef NARROW_H
#define NARROW_H
typedef struct narrow narrow_t;
narrow_t *narrow_new(int out_w, int out_h);          /* multiples of 16 */
void narrow_free(narrow_t *n);
/* One NAL unit WITHOUT start code in; writes one NAL WITHOUT start code.
 * returns its length, 0 = drop this NAL, -1 = error (narrow_error) */
int narrow_nal(narrow_t *n, const unsigned char *in, int len, unsigned char *out, int cap);
const char *narrow_error(narrow_t *n);
void narrow_visible(narrow_t *n, int w, int h);      /* size to show (SPS cropping), default = all */
int narrow_repeat(narrow_t *n, unsigned char *out, int cap);   /* NAL of a frame repeating the previous one */
int narrow_grey(narrow_t *n, unsigned char *out, int cap);     /* NAL of a grey key frame */
/* Whole buffer with 00 00 01 start codes in and out; returns output length or -1 */
int narrow_annexb(narrow_t *n, const unsigned char *in, int len, unsigned char *out, int cap);
#endif
