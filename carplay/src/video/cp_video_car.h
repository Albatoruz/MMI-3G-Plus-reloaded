/* CarPlay picture on the MMI's video chip, the Android Auto way: livefile offers the stream as a film,
 * the separate player cp-chip shows it, and our own decoder on the chip reads it. Without that decoder no film is started. */
#ifndef CP_VIDEO_CAR_H
#define CP_VIDEO_CAR_H
/* player = path of cp-chip, blank = the short 25 fps film, film = absolute path to offer,
 * decoder = cpdsp.bin: goes into the chip when the player is ready, before the film starts, and out again at the end. 0 = ok */
int  cp_vcar_start(const char *player, const char *blank, const char *film, const char *decoder, int fps);
void cp_vcar_show(int on);
int  cp_vcar_push(const unsigned char *annexb, int len);   /* 0 taken, -1 our decoder is not in the chip */
int  cp_vcar_tick(void);        /* call often; CHIP_... events */
int  cp_vcar_want_key(void);
void cp_vcar_stop(void);
#endif
