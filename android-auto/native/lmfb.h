/* A picture layer of our own from Audi's layer manager (/dev/layermanager), drawn by the CPU without the media
 * player. Interface read from layermanagerV2 and libgf.so.1 (K0942_4): docs/APP-CONNECT.md section 8. */
#ifndef LMFB_H
#define LMFB_H
#define LMFB_ARGB8888 0x80      /* 32 bit, 0xAARRGGBB */
#define LMFB_CPU_FAST 0x04      /* memory the CPU can reach quickly */
typedef struct {
    int id, w, h, cur;                          /* cur = index of the buffer to draw into */
    struct { unsigned sid, stride, format, flags; unsigned char *px, *map; void *surf; } b[2];   /* px = cacheable, for whole 32-byte lines + ocbp only */
    void *lib, *dev; int registered, nb;
    const char *step;                           /* what failed */
    int err;
#ifdef AMI_AVC
    int display_w, display_h;
#endif
} lmfb_t;
int  lmfb_open(lmfb_t *f, int id, int w, int h, unsigned flags);    /* 0 = ok */
int  lmfb_flip(lmfb_t *f);                      /* show buffer cur, then fetch the next one to draw into */
void lmfb_close(lmfb_t *f);                     /* must be called on every exit */
#endif
