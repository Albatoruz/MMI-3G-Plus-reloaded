/* Our C64x versions of libavc's heaviest functions (cp_avc_c64.c). */
#include "ih264_typedefs.h"
#include "ih264_inter_pred_filters.h"
#include "ih264_weighted_pred.h"
ih264_inter_pred_luma_ft cp_c64_luma;
ih264_inter_pred_chroma_ft cp_c64_chroma;
ih264_weighted_pred_ft cp_c64_weight_luma, cp_c64_weight_chroma;
