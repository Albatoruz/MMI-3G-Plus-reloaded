#include "cp_avc.h"
#include <stdlib.h>
#include <string.h>
#include "ih264_typedefs.h"
#include "iv.h"
#include "ivd.h"
#include "ih264d.h"

struct cp_avc { iv_obj_t *o; unsigned char *out, *t[3]; int w, h; long now, most; unsigned err; };
struct hd { void *raw; long n; };

static void *get(void *u, WORD32 al, WORD32 n)
{
    struct cp_avc *d = u; unsigned char *raw, *p; struct hd h;
    if (al < (int)sizeof(void *)) al = sizeof(void *);
    raw = malloc((size_t)n + al + sizeof h);
    if (!raw) return 0;
    p = (unsigned char *)(((uintptr_t)raw + sizeof h + al - 1) & ~(uintptr_t)(al - 1));
    h.raw = raw; h.n = n; memcpy(p - sizeof h, &h, sizeof h);
    d->now += n; if (d->now > d->most) d->most = d->now;
    return p;
}
static void put(void *u, void *p)
{ struct hd h; if (!p) return; memcpy(&h, (unsigned char *)p - sizeof h, sizeof h); ((struct cp_avc *)u)->now -= h.n; free(h.raw); }

struct cp_avc *cp_avc_open(int w, int h)
{
    struct cp_avc *d = calloc(1, sizeof *d);
    ih264d_create_ip_t ci; ih264d_create_op_t co;
    ih264d_ctl_set_config_ip_t si; ih264d_ctl_set_config_op_t so;
    ih264d_ctl_set_num_cores_ip_t ni; ih264d_ctl_set_num_cores_op_t no;
    if (!d) return 0;
    d->w = (w + 15) & ~15; d->h = (h + 15) & ~15;
    memset(&ci, 0, sizeof ci); memset(&co, 0, sizeof co);
    ci.s_ivd_create_ip_t.u4_size = sizeof ci; co.s_ivd_create_op_t.u4_size = sizeof co;
    ci.s_ivd_create_ip_t.e_cmd = IVD_CMD_CREATE;
    ci.s_ivd_create_ip_t.e_output_format = IV_YUV_420P;
    ci.s_ivd_create_ip_t.pf_aligned_alloc = get; ci.s_ivd_create_ip_t.pf_aligned_free = put; ci.s_ivd_create_ip_t.pv_mem_ctxt = d;
    if (ih264d_api_function(0, &ci, &co) != IV_SUCCESS) { free(d); return 0; }
    d->o = co.s_ivd_create_op_t.pv_handle; d->o->pv_fxns = (void *)ih264d_api_function; d->o->u4_size = sizeof(iv_obj_t);
    memset(&ni, 0, sizeof ni); memset(&no, 0, sizeof no); ni.u4_size = sizeof ni; no.u4_size = sizeof no;
    ni.e_cmd = IVD_CMD_VIDEO_CTL; ni.e_sub_cmd = (IVD_CONTROL_API_COMMAND_TYPE_T)IH264D_CMD_CTL_SET_NUM_CORES; ni.u4_num_cores = 1;
    memset(&si, 0, sizeof si); memset(&so, 0, sizeof so);
    si.s_ivd_ctl_set_config_ip_t.u4_size = sizeof si; so.s_ivd_ctl_set_config_op_t.u4_size = sizeof so;
    si.s_ivd_ctl_set_config_ip_t.e_cmd = IVD_CMD_VIDEO_CTL; si.s_ivd_ctl_set_config_ip_t.e_sub_cmd = IVD_CMD_CTL_SETPARAMS;
    si.s_ivd_ctl_set_config_ip_t.e_vid_dec_mode = IVD_DECODE_FRAME; si.s_ivd_ctl_set_config_ip_t.e_frm_skip_mode = IVD_SKIP_NONE;
    si.s_ivd_ctl_set_config_ip_t.e_frm_out_mode = IVD_DECODE_FRAME_OUT;       /* no waiting for display order */
    if (ih264d_api_function(d->o, &ni, &no) != IV_SUCCESS || ih264d_api_function(d->o, &si, &so) != IV_SUCCESS) { cp_avc_close(d); return 0; }
    return d;
}

int cp_avc_decode(struct cp_avc *d, const unsigned char *b, int n, struct cp_avc_pic *pic)
{
    int got = 0, bad = 0;
    if (!d->t[0]) {                       /* nobody gave a place for the pictures: our own */
        d->out = malloc((size_t)d->w * d->h * 3 / 2); if (!d->out) return -1;
        cp_avc_target(d, d->out, d->out + d->w * d->h, d->out + d->w * d->h + d->w * d->h / 4);
    }
    while (n > 4) {                       /* parameter sets and picture may need a call each */
        ih264d_video_decode_ip_t i; ih264d_video_decode_op_t o; int used, c = d->w * d->h;
        memset(&i, 0, sizeof i); memset(&o, 0, sizeof o);
        i.s_ivd_video_decode_ip_t.u4_size = sizeof i; o.s_ivd_video_decode_op_t.u4_size = sizeof o;
        i.s_ivd_video_decode_ip_t.e_cmd = IVD_CMD_VIDEO_DECODE;
        i.s_ivd_video_decode_ip_t.pv_stream_buffer = (void *)b; i.s_ivd_video_decode_ip_t.u4_num_Bytes = n;
        i.s_ivd_video_decode_ip_t.s_out_buffer.u4_num_bufs = 3;
        i.s_ivd_video_decode_ip_t.s_out_buffer.pu1_bufs[0] = d->t[0];
        i.s_ivd_video_decode_ip_t.s_out_buffer.pu1_bufs[1] = d->t[1];
        i.s_ivd_video_decode_ip_t.s_out_buffer.pu1_bufs[2] = d->t[2];
        i.s_ivd_video_decode_ip_t.s_out_buffer.u4_min_out_buf_size[0] = c;
        i.s_ivd_video_decode_ip_t.s_out_buffer.u4_min_out_buf_size[1] = i.s_ivd_video_decode_ip_t.s_out_buffer.u4_min_out_buf_size[2] = c / 4;
        if (ih264d_api_function(d->o, &i, &o) != IV_SUCCESS) { bad = 1; d->err = o.s_ivd_video_decode_op_t.u4_error_code; }
        if (o.s_ivd_video_decode_op_t.u4_output_present) {
            iv_yuv_buf_t *y = &o.s_ivd_video_decode_op_t.s_disp_frm_buf;
            pic->y = y->pv_y_buf; pic->u = y->pv_u_buf; pic->v = y->pv_v_buf;
            pic->w = y->u4_y_wd; pic->h = y->u4_y_ht; pic->ystride = y->u4_y_strd; pic->cstride = y->u4_u_strd; got = 1;
        }
        used = (int)o.s_ivd_video_decode_op_t.u4_num_bytes_consumed;
        if (used <= 0) break;
        b += used; n -= used;
    }
    return got ? 1 : bad ? -1 : 0;
}
long cp_avc_memory(const struct cp_avc *d) { return d->most + (d->out ? (long)d->w * d->h * 3 / 2 : 0); }
void cp_avc_target(struct cp_avc *d, unsigned char *y, unsigned char *u, unsigned char *v) { d->t[0] = y; d->t[1] = u; d->t[2] = v; }
unsigned cp_avc_error(const struct cp_avc *d) { return d->err; }
void cp_avc_close(struct cp_avc *d)
{
    ivd_delete_ip_t i; ivd_delete_op_t o;
    if (!d) return;
    memset(&i, 0, sizeof i); memset(&o, 0, sizeof o); i.u4_size = sizeof i; o.u4_size = sizeof o; i.e_cmd = IVD_CMD_DELETE;
    ih264d_api_function(d->o, &i, &o); free(d->out); free(d);
}
