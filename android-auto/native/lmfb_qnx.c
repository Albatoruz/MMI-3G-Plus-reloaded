#include <devctl.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "lmfb.h"
#ifdef AMI_AVC
#include <stdlib.h>
#include "ami_display.h"
#endif

#define LM_REGISTER   ((int)0xc0140500)     /* { id, w, h, flags, result } */
#define LM_UNREGISTER ((int)0x80040501)     /* { id } */
#define LM_GET_VFB    ((int)0xc0100503)     /* { id, sid, alpha sid, uid } */
#define LM_UPDATE_VFB ((int)0x80040504)     /* { id } */

static int (*dev_attach)(void **, const char *, void *);
static int (*dev_detach)(void *);
static int (*surf_attach)(void **, void *, unsigned);
static int (*surf_info)(void *, void *);
static int (*surf_free)(void *);

static int lm(int cmd, unsigned *m, int bytes)
{
    int e, fd = open("/dev/layermanager", O_RDWR);
    if (fd < 0) return errno;
    e = devctl(fd, cmd, m, bytes, NULL);
    close(fd);
    return e;
}
static int fail(lmfb_t *f, const char *step, int e) { f->step = step; f->err = e; return -1; }

static int fetch(lmfb_t *f)
{
    unsigned m[4], in[32]; int e, i;
    m[0] = f->id; m[1] = m[2] = m[3] = 0;
    if ((e = lm(LM_GET_VFB, m, sizeof m)) != EOK) return fail(f, "get buffer", e);
    for (i = 0; i < f->nb; i++) if (f->b[i].sid == m[1]) { f->cur = i; return 0; }
    if (f->nb == 2) return fail(f, "third buffer", (int)m[1]);
    i = f->nb;
    f->b[i].sid = m[1];
    if ((e = surf_attach(&f->b[i].surf, f->dev, m[1])) != 0) { f->b[i].surf = 0; return fail(f, "attach buffer", e); }
    memset(in, 0, sizeof in);
    surf_info(f->b[i].surf, in);                /* { sid, w, h, format, stride, address, physical[2], .. flags[10] } */
    f->b[i].format = in[3]; f->b[i].stride = in[4]; f->b[i].px = (unsigned char *)in[5]; f->b[i].flags = in[10];
    f->nb++;
    if ((int)in[1] < f->w || (int)in[2] < f->h || in[4] < (unsigned)f->w * 4 || (in[3] & 0xff) != 0x20 || !in[5])
        return fail(f, "unexpected buffer layout", (int)in[3]);
    {   /* the same memory a second time, cacheable (yuvdraw.c) */
        off64_t pa = 0; size_t got = 0, len = in[4] * f->h; unsigned h; unsigned char *m;
        if (mem_offset64((void *)in[5], NOFD, len, &pa, &got) || got < len || ((unsigned)pa & 31)) return fail(f, "buffer address", errno);
        h = (unsigned)pa & 4095;
        m = mmap64(0, len + h, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_PHYS, NOFD, pa - h);
        if (m == MAP_FAILED) return fail(f, "map buffer", errno);
        f->b[i].map = m; f->b[i].px = m + h;
    }
    f->cur = i;
    return 0;
}

int lmfb_open(lmfb_t *f, int id, int w, int h, unsigned flags)
{
    unsigned m[5]; int e; static char info[2048];
    memset(f, 0, sizeof *f); f->id = id; f->w = w; f->h = h;
    if (!(f->lib = dlopen("libgf.so.1", RTLD_NOW))) return fail(f, "libgf", errno);
    dev_attach = dlsym(f->lib, "gf_dev_attach"); dev_detach = dlsym(f->lib, "gf_dev_detach");
    surf_attach = dlsym(f->lib, "gf_surface_attach_by_sid"); surf_info = dlsym(f->lib, "gf_surface_get_info");
    surf_free = dlsym(f->lib, "gf_surface_free");
    if (!dev_attach || !dev_detach || !surf_attach || !surf_info || !surf_free) return fail(f, "libgf functions", 0);
    if ((e = dev_attach(&f->dev, NULL, info)) != 0) { f->dev = 0; return fail(f, "graphics device", e); }
#ifdef AMI_AVC
    if (getenv("MMI_AMI_VIEW")) {
        ami_query_primary(dlsym(f->lib,"gf_display_query"), f->dev, &f->display_w, &f->display_h);
        if (f->display_w && (f->display_w != w || f->display_h != h))
            return fail(f, "unsupported display mode", EINVAL);
    }
#endif
    m[0] = id; m[1] = w; m[2] = h; m[3] = flags; m[4] = 0;
    e = lm(LM_REGISTER, m, sizeof m);
#ifndef MMI_TEMPORARY
    if (e == EINVAL) {                          /* left over from an aa-hu that crashed or was killed (seen 2026-12-23): the number is ours alone */
        unsigned old = id;
        lm(LM_UNREGISTER, &old, sizeof old);
        m[0] = id; m[1] = w; m[2] = h; m[3] = flags; m[4] = 0;
        e = lm(LM_REGISTER, m, sizeof m);
    }
#endif
    if (e != EOK) return fail(f, "register layer", e);
    f->registered = 1;
    return fetch(f);
}

int lmfb_flip(lmfb_t *f)
{
    unsigned m = f->id; int e = lm(LM_UPDATE_VFB, &m, sizeof m);
    if (e != EOK) return fail(f, "show buffer", e);
    return fetch(f);
}

void lmfb_close(lmfb_t *f)
{
    unsigned m = f->id; int i;
    for (i = 0; i < f->nb; i++) if (f->b[i].map) munmap(f->b[i].map, f->b[i].stride * f->h + (f->b[i].px - f->b[i].map));
    for (i = 0; i < f->nb; i++) if (f->b[i].surf) surf_free(f->b[i].surf);
    f->nb = 0;
    if (f->registered) lm(LM_UNREGISTER, &m, sizeof m);
    f->registered = 0;
    if (f->dev) dev_detach(f->dev);
    f->dev = 0;
}
