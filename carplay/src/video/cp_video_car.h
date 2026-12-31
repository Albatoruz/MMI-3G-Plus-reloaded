/* CarPlay picture on the MMI's video chip, the Android Auto way: livefile offers the stream as a film,
 * the separate player cp-chip shows it, and our own decoder on the chip reads it. Without that decoder no film is started. */
#ifndef CP_VIDEO_CAR_H
#define CP_VIDEO_CAR_H
/* player = path of cp-chip, blank = the short 25 fps film, film = absolute path to offer,
 * The film always runs at 30 pictures a second, whatever the iPhone sends. decoder = cpdsp.bin: goes into the chip when the player is ready, before the film starts, and out again at the end. 0 = ok */
int  cp_vcar_start(const char *player, const char *blank, const char *film, const char *decoder);
void cp_vcar_show(int on);
int  cp_vcar_on_screen(void);
void cp_vcar_again(void);        /* Audi changed the screen: ours to the front again */
void cp_vcar_window(int on);     /* one of Audi's small windows (volume) in front of ours */
int  cp_vcar_push(const unsigned char *annexb, int len);   /* 0 taken, -1 our decoder is not in the chip */
int  cp_vcar_tick(void);        /* what happened since the last call: CHIP_... events; a thread of its own does the work */
struct cpd_stat;
int  cp_vcar_status(struct cpd_stat *s);     /* the decoder's counters, 0 = ok */
int  cp_vcar_want_key(void);
void cp_vcar_stop(void);
#endif
