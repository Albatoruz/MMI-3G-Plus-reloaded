/* Audi's media player refuses a High profile stream before it reaches the video chip. It only looks at the stream header (SPS).
 * So the head unit sends a Baseline header with the same picture size and keeps the real one beside it, in a NAL type (30) that
 * the standard leaves free. Our decoder on the chip puts the real one back. Own code, from the public H.264 standard (7.3.2.1). */
#ifndef CP_DRESS_H
#define CP_DRESS_H
/* Annex B in and out. Returns the new length (= n when there is no SPS), -1 if it does not fit or the SPS is not understood. */
int cp_dress(const unsigned char *in, int n, unsigned char *out, int max);
/* On the chip, in place: the real header back to type 7, the stand-in to type 31, which decoders skip. Returns how many. */
int cp_undress(unsigned char *b, int n);
/* The live film's filler: "show the last picture again". A NAL of type 30 with a word of ours; the player passes it on unread. */
#define CP_REPEAT_NAL "\x3e" "CPagain"
#define CP_REPEAT_LEN 8
int cp_is_repeat(const unsigned char *b, int n);
#endif
