/* Our High profile H.264 decoder: a small front for libavc (Apache-2.0, third_party/libavc), plain C, one thread.
 * Runs on the PC today; meant for the MMI's video chip. */
#ifndef CP_AVC_H
#define CP_AVC_H
struct cp_avc;
struct cp_avc_pic { const unsigned char *y, *u, *v; int w, h, ystride, cstride; };
struct cp_avc *cp_avc_open(int max_w, int max_h);
/* One picture (Annex B, with its parameter sets if any). 1 = pic filled in (valid until the next call), 0 = none, -1 = error */
int  cp_avc_decode(struct cp_avc *d, const unsigned char *b, int n, struct cp_avc_pic *pic);
/* The next pictures go straight to these places (y width = picture width, u and v half of it) instead of the decoder's own buffer. */
void cp_avc_target(struct cp_avc *d, unsigned char *y, unsigned char *u, unsigned char *v);
long cp_avc_memory(const struct cp_avc *d);       /* most bytes in use at once, pictures included */
unsigned cp_avc_error(const struct cp_avc *d);
void cp_avc_close(struct cp_avc *d);
#endif
