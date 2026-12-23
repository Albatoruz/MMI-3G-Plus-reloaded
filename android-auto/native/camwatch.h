/* Who owns the shared video input (VP1): the reversing camera or Android Auto? Audi's dev-videoctrl logs every change.
 * Camera on = "VP0: source changed to" (only Audi writes VP0). Off = "VP1: vcap disabled" after that.
 * While the camera is on nothing of ours may touch VP1, the layers or the capture width, except giving 720 back. */
#ifndef CAMWATCH_H
#define CAMWATCH_H
typedef struct { int up, held, retook; long off_at, took_at, on_at; } cam_t;      /* on_at: the shared input was switched on, by anybody */
enum { CAM_NOTHING, CAM_GIVE, CAM_GIVE_AGAIN, CAM_TAKE, CAM_SHOW_AGAIN };
void cam_line(cam_t *c, const char *text, long now_ms);     /* one line of the system log */
/* what to do now: GIVE = width 720; GIVE_AGAIN = also set the camera's input again (it came during our retake);
 * TAKE = picture back to Android Auto; SHOW_AGAIN = show it once more, in case Audi's menu came late */
int cam_step(cam_t *c, long now_ms);
/* MMI only (camwatch_qnx.c) */
int cam_open(void);                                         /* -1: log not readable */
int cam_poll(cam_t *c, long now_ms, int verbose);           /* reads what is new; -1 on error */
#endif
