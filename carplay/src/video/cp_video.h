/*
 * CarPlay video sink: turns the iPhone's AirPlay H.264 stream into the live "file" that Audi's own
 * media engine plays on the DM642 video chip - the same hardware-decode path the Android Auto project
 * proved is the fast one (full frame rate where the software decoder fell behind; see
 * docs/VIDEO-CHIP-TEST.md). This is a thin CarPlay-facing seam over avilive (the proven
 * live-H.264->file engine) + narrow (visible-rectangle crop). On the car the file is exposed by
 * livefile_qnx and the chip is set to 800x480 by vchip, composited by lmshow, with camwatch handling
 * the reversing camera - all reused from the Android Auto side unchanged.
 *
 * iPhones send High profile with CABAC, which only our own decoder on the video chip reads (src/dsp, loaded by cp-dsp). The film
 * is made by cplive.c: our changed copy of avilive.c, which gives Audi's player a stand-in header (docs/CARPLAY.md).
 */
#ifndef CP_VIDEO_H
#define CP_VIDEO_H

#include <stddef.h>

struct cp_video;

/* Open a sink for an 800x480-class display at `fps` (<=0 -> a safe default). Returns NULL on failure. */
struct cp_video *cp_video_open(int width, int height, int fps);

/* Push one AirPlay H.264 access unit (Annex B: parameter sets and/or one frame).
 * 0 = taken, -1 = a picture format our decoder cannot take (not 4:2:0 with 8 bits, interlaced, own scaling lists). */
int cp_video_push_au(struct cp_video *v, const unsigned char *annexb, int len);

/* 1 once the SPS+PPS are in and the file can be offered to the player. */
int  cp_video_ready(struct cp_video *v);

/* The player opens the film: begin at offset 0. Needed once after cp_video_ready(); pictures pushed earlier are not shown. */
void cp_video_play(struct cp_video *v, long long now_us);

/* iPhone pictures that are in the film, and pictures that could not be used. */
void cp_video_counts(struct cp_video *v, long *shown, long *errors);

/* 1 (once) when the iPhone should be asked for a key frame. */
int  cp_video_want_key(struct cp_video *v);

/* Advance the virtual-clock frame production; call often. `now_us` is microseconds. */
void cp_video_tick(struct cp_video *v, long long now_us);

/* The player reads the live file through this (negative returns: see avilive AVILIVE_WAIT/GONE). */
long cp_video_read(struct cp_video *v, long off, unsigned char *buf, long n);

/* Biggest phone picture that did not fit (0 = none); the iPhone is asked to shrink key frames. */
long cp_video_too_big(struct cp_video *v);

void cp_video_close(struct cp_video *v);

#endif /* CP_VIDEO_H */
