/* Our C64x versions of libavc's heaviest functions (cp_avc_c64.c). */
#include "ih264_typedefs.h"
#include "ih264_inter_pred_filters.h"
#include "ih264_weighted_pred.h"
ih264_inter_pred_luma_ft cp_c64_luma;
ih264_inter_pred_chroma_ft cp_c64_chroma;
ih264_weighted_pred_ft cp_c64_weight_luma, cp_c64_weight_chroma;
#include "ih264_deblk_edge_filters.h"
#include "ih264_trans_quant_itrans_iquant.h"
/* cp_avc_c64b.c: d = deblocking, l/c = luma/colour, h/v = edge lies/stands, w/s = weak/strong; it = inverse transform */
ih264_deblk_edge_bslt4_ft cp_c64_dlhw, cp_c64_dlvw;
ih264_deblk_edge_bs4_ft cp_c64_dlhs, cp_c64_dlvs;
ih264_deblk_chroma_edge_bslt4_ft cp_c64_dchw, cp_c64_dcvw;
ih264_deblk_chroma_edge_bs4_ft cp_c64_dchs, cp_c64_dcvs;
ih264_iquant_itrans_recon_ft cp_c64_it4, cp_c64_it4d, cp_c64_it8;
ih264_iquant_itrans_recon_chroma_ft cp_c64_it4c, cp_c64_it4cd;
