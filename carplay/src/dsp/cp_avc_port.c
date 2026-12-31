/* libavc without threads and without special instructions: replaces its ithread.c and function selector. Own code. */
#include "ih264_typedefs.h"
#include "ithread.h"
#include "iv.h"
#include "ivd.h"
#include "ih264_defs.h"
#include "ih264_size_defs.h"
#include "ih264_error.h"
#include "ih264_trans_quant_itrans_iquant.h"
#include "ih264_inter_pred_filters.h"
#include "ih264d_structs.h"
#include "ih264d_function_selector.h"
void ih264d_init_arch(dec_struct_t *d) { d->e_processor_arch = ARCH_NA; }
void cp_cabac_table(void);
#ifdef _TMS320C6X
#include "cp_avc_c64.h"
#endif
void ih264d_init_function_ptr(dec_struct_t *d)
{
    ih264d_init_function_ptr_generic(d); cp_cabac_table();
#if defined _TMS320C6X && !defined CP_PLAIN
    { int i; for (i = 0; i < 16; i++) d->apf_inter_pred_luma[i] = cp_c64_luma; }
    d->pf_iquant_itrans_recon_luma_4x4 = cp_c64_it4; d->pf_iquant_itrans_recon_luma_4x4_dc = cp_c64_it4d; d->pf_iquant_itrans_recon_luma_8x8 = cp_c64_it8;
    d->pf_iquant_itrans_recon_chroma_4x4 = cp_c64_it4c; d->pf_iquant_itrans_recon_chroma_4x4_dc = cp_c64_it4cd;
    d->pf_deblk_luma_horz_bslt4 = cp_c64_dlhw; d->pf_deblk_luma_vert_bslt4 = cp_c64_dlvw; d->pf_deblk_luma_horz_bs4 = cp_c64_dlhs; d->pf_deblk_luma_vert_bs4 = cp_c64_dlvs;
    d->pf_deblk_chroma_horz_bslt4 = cp_c64_dchw; d->pf_deblk_chroma_vert_bslt4 = cp_c64_dcvw; d->pf_deblk_chroma_horz_bs4 = cp_c64_dchs; d->pf_deblk_chroma_vert_bs4 = cp_c64_dcvs;
    d->pf_inter_pred_chroma = cp_c64_chroma; d->pf_weighted_pred_luma = cp_c64_weight_luma; d->pf_weighted_pred_chroma = cp_c64_weight_chroma;
#endif
}
UWORD32 ithread_get_handle_size(void) { return 8; }
UWORD32 ithread_get_mutex_lock_size(void) { return 8; }
UWORD32 ithread_get_cond_size(void) { return 8; }
WORD32 ithread_get_mutex_struct_size(void) { return 8; }
WORD32 ithread_get_cond_struct_size(void) { return 8; }
UWORD32 ithread_get_sem_struct_size(void) { return 8; }
WORD32 ithread_create(void *t, void *a, void *f, void *g) { (void)t; (void)a; (void)f; (void)g; return -1; }
WORD32 ithread_join(void *t, void **v) { (void)t; (void)v; return 0; }
void ithread_exit(void *v) { (void)v; }
WORD32 ithread_mutex_init(void *m) { (void)m; return 0; }
WORD32 ithread_mutex_destroy(void *m) { (void)m; return 0; }
WORD32 ithread_mutex_lock(void *m) { (void)m; return 0; }
WORD32 ithread_mutex_unlock(void *m) { (void)m; return 0; }
WORD32 ithread_cond_init(void *c) { (void)c; return 0; }
WORD32 ithread_cond_destroy(void *c) { (void)c; return 0; }
WORD32 ithread_cond_wait(void *c, void *m) { (void)c; (void)m; return 0; }
WORD32 ithread_cond_signal(void *c) { (void)c; return 0; }
WORD32 ithread_cond_broadcast(void *c) { (void)c; return 0; }
void ithread_yield(void) {}
void ithread_usleep(UWORD32 t) { (void)t; }
void ithread_set_name(CHAR *n) { (void)n; }
WORD32 ithread_set_affinity(WORD32 c) { (void)c; return 0; }
#ifdef _TMS320C6X      /* TI's library has none */
unsigned strnlen(const char *s, unsigned n) { unsigned i = 0; while (i < n && s[i]) i++; return i; }
#endif
