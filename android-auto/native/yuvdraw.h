#ifndef YUVDRAW_H
#define YUVDRAW_H
void yuv_init(int full_range);
/* Draws what changed. have[] = content numbers and shadow = YUV copy (w * h * 3 / 2) of what dst shows; both belong to
 * one buffer and are updated. First use: yuv_blank(). Blocks with a new number are compared 8 pixels at a time:
 * the phone re-sends a lot that is already there. Returns the number of blocks looked at; yuv_lines counts pieces drawn. */
void yuv_blank(unsigned *have, unsigned char *shadow, int mbs, unsigned char *dst, unsigned stride);
int yuv_draw(const unsigned char *pic, int mbw, int mbh, const unsigned *now, unsigned *have, unsigned char *shadow,
             unsigned char *dst, unsigned stride);
extern int yuv_lines;
void px_row(unsigned *dst, const unsigned *src, int n);   /* n pixels (multiple of 8) into graphics memory */
#endif
