/* Which kind of H.264 is this? Read from the stream's own SPS and PPS. Own code. */
#ifndef CP_H264_H
#define CP_H264_H
struct cp_h264_kind { int profile, level, cabac; };   /* -1 = not seen yet; profile 66 Baseline, 77 Main, 100 High */
void cp_h264_kind_init(struct cp_h264_kind *k);
void cp_h264_look(struct cp_h264_kind *k, const unsigned char *annexb, int len);
/* 1 = Audi's own decoder takes it, 0 = it does not, -1 = not known yet */
int cp_h264_audi_ok(const struct cp_h264_kind *k);
#endif
