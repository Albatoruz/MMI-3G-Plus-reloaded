/* SPDX-License-Identifier: GPL-3.0-only */
/* Wired CarPlay. Keep h264bsd for CAVLC. Run c64avc's portable C path for
 * CABAC, with private RAM buffers and no DSP loader, hardware or DMA access. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ami_avc.h"
#include "c64avc.h"
#include "dsp_h264.h"
#include "fbscreen.h"

#define W 800
#define H 480
#define ROWS (H / 16)
#define SPACE (C64AVC_SDRAM_MIN + 512u * 1024u)
static struct {
    void (*trace)(const char *);
    unsigned char sps[516];
    unsigned sps_bytes;
    int mode, previous;
    unsigned slices, pictures, errors, configs, pps, idrs;
    unsigned char *arena, *planar;
    unsigned char changed[ROWS];
    c64avc_dec_t *decoder;
} avc;

static void note(const char *fmt, ...)
{
    char line[180];
    va_list ap;
    va_start(ap,fmt);
    vsnprintf(line,sizeof line,fmt,ap);
    va_end(ap);
    avc.trace(line);
}

void ami_avc_open(void (*trace)(const char *))
{
    memset(&avc,0,sizeof avc);
    avc.mode = avc.previous = -1;
    avc.trace = trace;
}

void ami_avc_close(void)
{
    note("AVC summary: SPS=%u slices=%u IDR slices=%u drawn=%u errors=%u",
         avc.configs,avc.slices,avc.idrs,fbs_draws(),avc.errors);
    free(avc.arena);
    avc.arena = NULL;
}

static int init_cabac(void)
{
    c64avc_cfg_t cfg;
    unsigned char *p;
    if (avc.decoder) return 0;
    if (!avc.arena)
        avc.arena = malloc(127 + C64AVC_L2STATE_MIN + C64AVC_L2SCR_MIN + SPACE + W*H*3/2);
    if (!avc.arena) return C64AVC_ERR_MEM;
    p = (unsigned char *)(((uintptr_t)avc.arena + 127) & ~(uintptr_t)127);
    memset(&cfg,0,sizeof cfg);
    cfg.l2_state = p;
    cfg.l2_state_bytes = C64AVC_L2STATE_MIN;
    cfg.l2_scratch = p += cfg.l2_state_bytes;
    cfg.l2_scratch_bytes = C64AVC_L2SCR_MIN;
    cfg.sdram = p += cfg.l2_scratch_bytes;
    cfg.sdram_bytes = SPACE;
    avc.planar = p + SPACE;
    avc.decoder = c64avc_init(&cfg);
    return avc.decoder ? 0 : C64AVC_ERR_MEM;
}

static int cabac(const unsigned char *nal, unsigned len)
{
    c64avc_frame_t frame;
    c64avc_sps_info_t info;
    int row, full, rc;
    c64avc_set_chg_rows(avc.decoder,avc.changed,ROWS,avc.previous);
    rc = c64avc_decode_nal(avc.decoder,nal,len,avc.slices,&frame);
    if (rc < 0) {
        avc.previous = -1;
        return rc;
    }
    if (!frame.valid) return 0;
    if (frame.width != W || frame.height != H || frame.y_stride < W || frame.uv_stride < W)
        return C64AVC_ERR_UNSUPPORTED;
    c64avc_get_sps(avc.decoder,&info);
    full = c64avc_take_chg_full(avc.decoder,NULL) || avc.previous < 0;
    /* NV12 -> planar 4:2:0. Maintain a complete current picture across
     * skipped rows. Each graphics buffer has its own change history. */
    for (row=0; row<ROWS; row++) {
        int j;
        if (!full && !avc.changed[row]) continue;
        avc.changed[row] = 1;
        for (j=row*16; j<row*16+16; j++)
            memcpy(avc.planar+j*W,frame.y+j*frame.y_stride,W);
        for (j=row*8; j<row*8+8; j++) {
            int x;
            const unsigned char *uv = frame.uv+j*frame.uv_stride;
            unsigned char *u = avc.planar+W*H+j*(W/2), *v = u+W*H/4;
            for (x=0; x<W/2; x++) {
                u[x] = uv[2*x];
                v[x] = uv[2*x+1];
            }
        }
    }
    avc.previous = frame.dpb_slot;
    if (!avc.pictures++) note("CABAC first picture %ux%u", (unsigned)frame.width,(unsigned)frame.height);
    fbs_planar(avc.planar,avc.changed,info.full_range);
    memset(avc.changed,0,sizeof avc.changed);
    return 0;
}

static int feed(unsigned char *data, unsigned prefix, unsigned size)
{
    unsigned char *nal = data+prefix;
    unsigned len = size-prefix, type = nal[0]&31;
    if (nal[0]&128) return C64AVC_ERR_BITSTREAM;
    if (type==7) {
        struct dsp_sps s;
        avc.sps_bytes = 0;
        avc.mode = -1;
        if (len>sizeof avc.sps-4 || dsp_sps_parse(nal,len,&s)) return C64AVC_ERR_BITSTREAM;
        if (++avc.configs<=3)
            note("H264 SPS profile=%u level=%u size=%ux%u chroma=%u bits=%u refs=%u",
                 s.profile_idc,s.level_idc,s.width,s.height,s.chroma_format_idc,s.bit_depth_luma,s.max_num_ref_frames);
        if (s.width!=W || s.height!=H || s.chroma_format_idc!=1 || s.bit_depth_luma!=8 ||
            s.bit_depth_chroma!=8 || !s.frame_mbs_only) return C64AVC_ERR_UNSUPPORTED;
        memcpy(avc.sps,"\0\0\0\1",4);
        memcpy(avc.sps+4,nal,len);
        avc.sps_bytes = len+4;
        return 0;
    }
    if (type==8) {
        unsigned char copy[sizeof avc.sps];
        int rc;
        avc.mode = dsp_pps_cabac(nal,len);
        if (avc.mode<0) return C64AVC_ERR_BITSTREAM;
        if (!avc.sps_bytes) return C64AVC_ERR_NO_SPS;
        if (++avc.pps<=3)
            note("H264 PPS entropy=%s decoder=%s",avc.mode?"CABAC":"CAVLC",avc.mode?"c64avc C":"h264bsd");
        if (avc.mode) {
            rc = init_cabac();
            if (rc) return rc;
            rc = cabac(avc.sps+4,avc.sps_bytes-4);
            if (rc) return rc;
            return cabac(nal,len);
        }
        memcpy(copy,avc.sps,avc.sps_bytes);
        fbs_push(copy,avc.sps_bytes);
        fbs_push(data,size);
        return 0;
    }
    if (type!=1 && type!=5) return 0;
    if (!avc.slices++) note("First H264 slice type=%u bytes=%u",type,len);
    if (type==5 && !avc.idrs++) note("First IDR slice");
    if (avc.mode<0 || !avc.sps_bytes) return C64AVC_ERR_NO_PPS;
    if (avc.mode) return avc.decoder ? cabac(nal,len) : C64AVC_ERR_MEM;
    fbs_push(data,size);
    return 0;
}

static int start(const unsigned char *d,int n,int pos,int *prefix)
{
    for (;pos+2<n;pos++) {
        if (d[pos] || d[pos+1]) continue;
        if (d[pos+2]==1) { *prefix=3; return pos; }
        if (pos+3<n && !d[pos+2] && d[pos+3]==1) { *prefix=4; return pos; }
    }
    *prefix=0;
    return n;
}

int ami_avc_push(unsigned char *d,int n)
{
    int prefix, pos=start(d,n,0,&prefix), failed=0;
    if (pos!=0) {
        if (++avc.errors<=4) note("AVC framing error bytes=%d",n);
        return -1;
    }
    while (pos<n) {
        int next_prefix, next=start(d,n,pos+prefix,&next_prefix);
        int type=next>pos+prefix ? d[pos+prefix]&31 : 0;
        int rc=type ? feed(d+pos,prefix,next-pos) : C64AVC_ERR_BITSTREAM;
        if (rc<0) {
            if (type==7 || type==8) avc.mode = -1;
            if (++avc.errors<=4) note("AVC decoder error=%d NAL=%d bytes=%d",rc,type,next-pos-prefix);
            failed=1;
        }
        pos=next;
        prefix=next_prefix;
    }
    return failed ? -1 : 0;
}
