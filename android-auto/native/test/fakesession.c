/* PC test build of the whole aa-hu main program (test/viewtest.py): phone, screen and live file are played here.
 * Phone present = a file "phone" in the working folder. The screen's history goes to layers.txt. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <io.h>
#include <windows.h>
#include "../aa.h"
#include "../lmfb.h"
#include "../lmshow.h"
#include "../livefile.h"
static int note_resync; int livefile_20min; int aa_usb_hard; volatile int aa_hidden; void (*aa_exit)(void);
static unsigned buf[2][800 * 480]; static int params, pushed;
static void note(const char *f, int a) { FILE *o = fopen("layers.txt", "a"); if (o) { fprintf(o, f, a); fclose(o); } }
int lmfb_open(lmfb_t *f, int id, int w, int h, unsigned fl) { memset(f, 0, sizeof *f); f->b[0].px = (void *)buf[0]; f->b[1].px = (void *)buf[1]; f->b[0].stride = f->b[1].stride = w * 4; return 0; }
int lmfb_flip(lmfb_t *f) { f->cur ^= 1; return 0; }
void lmfb_close(lmfb_t *f) { }
int lm_show(const int *l, int n) { if (n == 2) note(l[0] == 16 ? "aa-hu 16 %d\n" : "aa-hu ? %d\n", l[1]); else note("aa-hu %d\n", l[0]); return 0; }
static int phone(void) { return !access("phone", 0); }
static void gone(void *c) { }
int aa_usb_open(aa_transport_t *t, int wait_s) { double e = aa_uptime() + wait_s; while (aa_uptime() < e) { if (phone()) { t->close = gone; if (!access("wifi", 0)) aa_via_wifi = 1; return 0; } if (aa_nap(.05)) return -3; } return -3; }
void aa_night(int on) { aa_log("fake: phone gets night %d", on); }
void aa_driving(int on) { (void)on; }
int aa_arrow_repeat = 1, aa_swipe_clicks = 3, aa_ud_style = 0, aa_arrow_ms = 80, aa_proto_minor = 6, aa_nav_type = 1;
int aa_usb_state(void) { return phone(); }
int aa_link_init(aa_transport_t *t) { return 0; }
void aa_link_free(void) { }
int livefile_start(const char *p, int w, int h, int f, int l, void (*log)(const char *, ...)) { return 0; }
/* like the real film: the picture format is known once a parameter set (NAL 7) has come in this session */
void livefile_push(const unsigned char *d, int n) { int i; for (i = 0; i + 4 < n; i++) if (!d[i] && !d[i + 1] && d[i + 2] == 1 && (d[i + 3] & 31) == 7) params = 1; pushed++; }
void livefile_session(void) { params = 0; }
void livefile_resync(void) { note_resync++; }
long livefile_too_big(void) { long n = 0; FILE *g = fopen("toobig", "r"); if (g) { if (fscanf(g, "%ld", &n) != 1) n = 0; fclose(g); } return n; }
const char *aa_wifi_too; int aa_via_wifi, aa_ping;
int aa_wifi_open(aa_transport_t *t, const char *w, int port, int wait) { (void)t; (void)w; (void)port; (void)wait; return -1; }
int aa_wifi_try(aa_transport_t *t) { (void)t; return -1; }
char aa_wifi_ready[600]; void aa_wifi_ready_mark(int on) { (void)on; }
int aa_tls_prepare(const char *c, const char *k) { (void)c; (void)k; return 0; }
long avilive_sample = 81920;
int livefile_ready(void) { return params; }
/* the button log (aa_session.c) and the film's mark (livefile_qnx.c): stand-ins */
int aa_key_mark;
void livefile_mark(void) { }
int livefile_mark_times(double *in_ms, double *rd_ms) { (void)in_ms; (void)rd_ms; return 0; }
void aa_path_stamp(char *c) { char *t = strstr(c, " ~w"); if (t) *t = 0; }
void aa_path_film(int r, double in_ms, double rd_ms) { (void)r; (void)in_ms; (void)rd_ms; }
int livefile_want_key(void) { return 0; }
void livefile_stop(void) { }
int aa_session_run(const aa_opts_t *o, const aa_sinks_t *s, int (*poll)(char *, size_t))
{
    static unsigned char v[900000]; char c[64]; int n = 0, at = 0, run = !aa_hidden, k = 0; FILE *f = fopen("video.h264", "rb");
    if (f) { n = (int)fread(v, 1, sizeof v, f); fclose(f); }
    {   FILE *g = fopen("slowtls", "r"); int ms = 0;      /* "N": the connection setup blocks the main loop N ms, as the encryption on a busy MMI */
        if (g) { if (fscanf(g, "%d", &ms) != 1) ms = 0; fclose(g); remove("slowtls"); if (ms > 0) { aa_log("fake: setup blocks %d ms", ms); Sleep(ms); } } }
    aa_log("fake: session, pictures %s", run ? "on" : "off");
    while (phone()) {
        {   static int left; static short w[320]; static int q; FILE *g = fopen("speak", "r"); int i;       /* "N": N ms of a rising count */
            if (g) { if (fscanf(g, "%d", &left) != 1) left = 0; fclose(g); remove("speak"); if (left) { s->audio_state(5, 1); q = 0; } }
            for (i = 0; left > 0 && i < 2; i++) { int j; for (j = 0; j < 320; j++) w[j] = (short)++q; s->audio(5, (unsigned char *)w, 640); left -= 20; if (left <= 0) s->audio_state(5, 0); }
        }
        {   static int mleft; static unsigned mq; static short w[1920]; FILE *g = fopen("music", "r"); int i;   /* "N": N ms of music (48 kHz stereo), a count */
            if (g) { if (fscanf(g, "%d", &mleft) != 1) mleft = 0; fclose(g); remove("music"); }
            for (i = 0; mleft > 0 && i < 2; i++) { int j; for (j = 0; j < 1920; j++) w[j] = (short)(mq++ & 0x7fff); s->audio(4, (unsigned char *)w, 3840); mleft -= 20; }
        }
        {   static int on; int want = !access("listen", 0); unsigned char m[MIC_CHUNK];          /* file "listen" = the assistant listens */
            if (want && !on) { int e = s->mic_open(); on = 1; aa_log("fake: microphone %s", e ? "refused" : "open"); }
            if (on && !want) { s->mic_close(); on = 0; aa_log("fake: microphone closed"); }
            while (on && s->mic_chunk(m)) { FILE *g = fopen("said.pcm", "ab"); fwrite(m, 1, sizeof m, g); fclose(g); }
        }
        while (poll(c, sizeof c)) {
            aa_log("fake: phone gets %s", c);
            if (!strcmp(c, "quit")) return 1;
            if (!strcmp(c, "pause")) run = 0;
            if (!strcmp(c, "refresh") && !aa_hidden) { run = 1; at = 0; }
        }
        if (run && at < n) {                         /* one NAL unit; the parameter sets go together with the next one */
            static unsigned char one[300000]; int e = at + 4, t = v[at + 4] & 31;
            while (e + 4 < n && !(v[e] == 0 && v[e + 1] == 0 && v[e + 2] == 0 && v[e + 3] == 1 && (t = v[e + 4] & 31, 1))) e++;
            if (e + 4 >= n) e = n;
            if (e - at < (int)sizeof one) { memcpy(one, v + at, e - at); s->video(one, e - at); }
            at = e; if (at >= n) at = 0;
        }
        if (++k % 100 == 0) aa_log("fake: %d pictures to the chip", pushed);
        Sleep(20);
    }
    return -1;
}
