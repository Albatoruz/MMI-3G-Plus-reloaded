/* cp_avc_cabac.c: our own readers of coefficient blocks, in libavc's shape */
#ifndef CP_AVC_CABAC_H
#define CP_AVC_CABAC_H
void cp_cabac_table(void);
UWORD8 cp_read_coeff4x4(dec_bit_stream_t *bs, UWORD32 cat, bin_ctxt_model_t *sig, dec_struct_t *dec, bin_ctxt_model_t *coded);
void cp_read_coeff8x8(dec_bit_stream_t *bs, dec_struct_t *dec, dec_mb_info_t *mb);
#endif
