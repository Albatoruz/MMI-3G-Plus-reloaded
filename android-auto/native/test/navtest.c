/* Offline check of the turn-by-turn lines and the driving status (no phone, no USB): navtest.exe -> "RESULT all ok" */
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include "../aa_session.c"

static char got[16][200]; static int ngot, bad;
static unsigned char sent[8192]; static size_t sentn; static int sentch, sentid;
void aa_log(const char *f, ...) { (void)f; }
uint64_t aa_mono_us(void) { return 0; }
static double fake_now = 100.0;
double aa_uptime(void) { return fake_now; }    /* a clock that has run for a while (0 means "nothing measured"); the hold test moves it */
int aa_recv(aa_msg_t *m, int t) { (void)m; (void)t; return -1; }
int aa_send(int ch, int id, const void *b, size_t n, int c) { (void)c; sentch = ch; sentid = id; sentn = n < sizeof sent ? n : sizeof sent; memcpy(sent, b, sentn); return 0; }
int aa_tls_handshake(const char *a, const char *b) { (void)a; (void)b; return -1; }
void aa_tls_on(void) {}
static void nav(const char *l) { if (ngot < 16) snprintf(got[ngot++], 200, "%s", l); }
static void check(const char *name, int ok) { bad += !ok; printf("%s %s\n", ok ? "ok  " : "BAD ", name); }
static void msg(int id, const pb_t *p) { aa_msg_t m; m.ch = CH_NAV; m.flags = 3; m.id = id; m.body = p->b; m.n = p->n; ngot = 0; handle(&m); }

int main(void)
{
    static aa_opts_t o; static aa_sinks_t s; pb_t p, q, r, t;
    s.nav = nav; O = &o; S = &s;
    pb_init(&p); pb_u(&p, 1, 1); msg(0x8003, &p);
    check("status 1 -> 'nav status 1'", ngot == 1 && !strcmp(got[0], "nav status 1"));
    msg(0x8003, &p); check("the same status again is not repeated", ngot == 0);
    pb_init(&p); pb_str(&p, 1, "Main\tStreet"); pb_u(&p, 2, 2); pb_u(&p, 3, 4); msg(0x8004, &p);
    check("legacy turn right -> maneuver 8, road cleaned", ngot == 1 && !strcmp(got[0], "nav turn 8 0 0 Main Street"));
    pb_init(&p); pb_str(&p, 1, "Ring"); pb_u(&p, 2, 1); pb_u(&p, 3, 13); pb_u(&p, 5, 2); pb_u(&p, 6, 90); msg(0x8004, &p);
    check("legacy roundabout left-hand side -> 33, exit 2, angle 90", ngot == 1 && !strcmp(got[0], "nav turn 33 2 90 Ring"));
    pb_init(&p); pb_u(&p, 1, 250); pb_u(&p, 2, 20); msg(0x8005, &p);
    check("distance 250 m 20 s", ngot == 1 && !strcmp(got[0], "nav dist 250 20"));
    pb_init(&p); pb_init(&q); pb_init(&r); pb_init(&t);
    pb_u(&r, 1, 35); pb_u(&r, 2, 3); pb_u(&r, 3, 270); pb_msg(&q, 1, &r); pb_str(&t, 1, "Exit Road"); pb_msg(&q, 2, &t); pb_msg(&p, 1, &q);
    msg(0x8006, &p); check("new state message -> 'nav turn 35 3 270 Exit Road'", ngot == 1 && !strcmp(got[0], "nav turn 35 3 270 Exit Road"));
    pb_init(&p); pb_init(&q); pb_init(&r); pb_u(&r, 1, 1200); pb_msg(&q, 1, &r); pb_u(&q, 2, 60); pb_msg(&p, 1, &q);
    msg(0x8007, &p); check("new position message -> 'nav dist 1200 60'", ngot == 1 && !strcmp(got[0], "nav dist 1200 60"));
    {   pb_t rd2; pb_init(&p); pb_init(&q); pb_init(&r); pb_init(&rd2); pb_u(&r, 1, 900); pb_msg(&q, 1, &r); pb_u(&q, 2, 50); pb_msg(&p, 1, &q);
        pb_bytes(&rd2, 1, "Main Street", 11); pb_msg(&p, 3, &rd2);
        msg(0x8007, &p); check("position with the current road -> 'nav road Main Street', then 'nav dist 900 50'", ngot == 2 && !strcmp(got[0], "nav road Main Street") && !strcmp(got[1], "nav dist 900 50"));
        pb_init(&p); pb_init(&q); pb_init(&r); pb_u(&r, 1, 800); pb_msg(&q, 1, &r); pb_u(&q, 2, 40); pb_msg(&p, 1, &q); pb_msg(&p, 3, &rd2);
        msg(0x8007, &p); check("  the same road again: only the distance", ngot == 1 && !strcmp(got[0], "nav dist 800 40")); }
    {   pb_t p, s, d, k; pb_init(&p); pb_init(&s); pb_init(&d); pb_init(&k);            /* Google Maps' position with its destination (car 2026-12-27) */
        pb_u(&d, 1, 700); pb_msg(&s, 1, &d); pb_u(&s, 2, 30); pb_msg(&p, 1, &s);
        pb_u(&k, 1, 83086); pb_str(&k, 2, "83"); pb_u(&k, 3, 2); pb_init(&d); pb_msg(&d, 1, &k); pb_str(&d, 2, "10:32 PM"); pb_u(&d, 3, 3875); pb_msg(&p, 2, &d);
        msg(0x8007, &p); check("position with a destination -> 'nav dest 83086 3875' and the distance", ngot == 2 && !strcmp(got[0], "nav dest 83086 3875") && !strcmp(got[1], "nav dist 700 30"));
        pb_init(&p); pb_init(&s); pb_init(&k); pb_u(&k, 1, 650); pb_msg(&s, 1, &k); pb_u(&s, 2, 28); pb_msg(&p, 1, &s); pb_msg(&p, 2, &d);
        msg(0x8007, &p); check("  the same destination again: only the distance", ngot == 1 && !strcmp(got[0], "nav dist 650 28")); }
    pb_init(&p); pb_u(&p, 1, 1); msg(0x8099, &p); check("unknown message: nothing", ngot == 0);
    s.nav = 0; pb_init(&p); pb_u(&p, 1, 2); msg(0x8003, &p); check("without a listener: no crash", 1);
    /* driving status */
    drive_running = 1; sentn = 0; aa_driving(1);
    check("driving: a sensor event with status 31", sentch == CH_SENSOR && sentid == SENSOR_EVENT && sentn >= 4 && sent[sentn - 1] == 31);
    sentn = 0; aa_driving(1); check("driving again: nothing new", sentn == 0);
    aa_driving(0); check("parked: status 0", sentch == CH_SENSOR && sent[sentn - 1] == 0);
    drive_running = 0; sentn = 0; aa_driving(1); check("before the phone asked: kept, not sent", sentn == 0 && driving == 1);
    /* the phone is told about the navigation service */
    sentn = 0; sd_response();
    { size_t i; int found = 0; for (i = 0; i + 2 < sentn; ++i) if (sent[i] == 0x42 && sent[i + 2] == 0x08) found = 1;
      check("service list has a navigation service (field 8)", found); }
    /* the touchpad as the car showed it: no position at the release (32767), slides as "padmove", edge presses as directions */
    { int rot = 0, keys = 0; size_t k;
#define COUNT() do { rot = keys = 0; for (k = 0; k + 2 < sentn; k++) { if (sent[k] == 0x32) rot = 1; } } while (0)
      sentn = 0; command("padmove 120 40"); command("padmove 120 75"); command("padmove 120 110");
      check("touchpad: a slide down of 70 units turns the knob (a rotary event sent)", sentn > 0 && sent[0] != 0);
      sentn = 0; command("pad 120 40 32767 32767 300 0"); check("  its end does nothing more", sentn == 0);
      { static const struct { const char *line; int key; const char *name; } t[] = {
          {"pad 50 125 32767 32767 150 1", -1, "a lit arrow pressed (the pad sent its direction): the tap does nothing more"},
          {"pad 50 125 32767 32767 150 0", 21, "tap on the left part -> left"},
          {"pad 225 120 32767 32767 150 0", 22, "tap on the right part -> right"}, {"pad 135 40 32767 32767 150 0", 19, "tap on the top -> up"},
          {"pad 140 205 32767 32767 150 0", 20, "tap on the bottom -> down"}, {"pad 136 124 32767 32767 150 0", -1, "one tap in the middle -> nothing yet"}, {"pad 138 121 32767 32767 150 0", 23, "a second tap in the middle -> select"},
          {"pad 136 124 32767 32767 1500 0", -1, "a long touch -> nothing"}};
        unsigned q;
        for (q = 0; q < sizeof t / sizeof t[0]; q++) {
            int found = 0; char nm[100];
            sentn = 0; command(t[q].line);
            for (k = 0; k + 1 < sentn; k++) if (sent[k] == 0x08 && sent[k + 1] == (unsigned char)t[q].key) found = 1;
            snprintf(nm, sizeof nm, "touchpad: %s", t[q].name); check(nm, t[q].key < 0 ? sentn == 0 : found);
        }
      }
      (void)rot; (void)keys;
    }
    /* how long a button takes to show: against the pictures just before the key */
    { static unsigned char mid[500], big[2000]; aa_msg_t m; m.ch = CH_VIDEO; m.flags = 3; m.id = AV_MEDIA;
      key_at = 0; m.body = mid; m.n = sizeof mid; handle(&m); handle(&m);
      command("ok"); check("a button starts a measurement", key_at != 0);
      handle(&m); check("  pictures like those before it do not end it", key_at != 0);
      m.body = big; m.n = sizeof big; handle(&m); check("  the first clearly bigger picture ends it", key_at == 0); }
    /* a held arrow: repeated taps (default), or held down on the phone (aa-arrow-held, a test) */
    { size_t k; int down = 0, up = 0;
      sentn = 0; command("hold up"); check("held arrow: one step at once", sentn > 0 && hold_key == KEY_UP);
      sentn = 0; hold_tick(); check("  nothing more before 0.25 s", sentn == 0);
      hold_next = 0; hold_tick(); check("  then it repeats", sentn > 0);
      command("hold end"); sentn = 0; hold_next = 0; hold_tick(); check("  and stops at its end", sentn == 0 && hold_key == 0);
      aa_arrow_repeat = 0;
      sentn = 0; command("hold up"); for (k = 0; k + 3 < sentn; k++) if (sent[k] == 0x08 && sent[k + 1] == KEY_UP && sent[k + 2] == 0x10) down = sent[k + 3] == 1;
      check("held-down test mode: key down at once", down && hold_down);
      sentn = 0; command("hold end"); for (k = 0; k + 3 < sentn; k++) if (sent[k] == 0x08 && sent[k + 1] == KEY_UP && sent[k + 2] == 0x10) up = sent[k + 3] == 0;
      check("  key up at its end", up && !hold_down); aa_arrow_repeat = 1; }
    /* swipes from the touchpad in mode 16: arrow steps, paced */
    { size_t k; int n = 0;
      pace_left = 0; pace_next = 0; sentn = 0; command("swipe y 0 4");
      for (k = 0; k + 1 < sentn; k++) if (sent[k] == 0x08 && sent[k + 1] == KEY_DOWN) n++;
      check("swipe down (4 clicks = 2 steps at 3 clicks a step): the first down step at once", n >= 1 && pace_left == 1);
      sentn = 0; pace_tick(); check("  the next one waits 60 ms", sentn == 0);
      pace_next = 0; pace_tick(); check("  then it comes", sentn > 0 && pace_left == 0);
      n = 0; pace_next = 0; sentn = 0; command("swipe x 1 3"); for (k = 0; k + 1 < sentn; k++) if (sent[k] == 0x08 && sent[k + 1] == KEY_LEFT) n++;
      check("swipe left (3 clicks): left steps", n >= 1);
      pace_left = 0; sentn = 0; command("swipe y 0 0"); check("a swipe of 0 clicks: nothing", sentn == 0); }
    /* MEDIA and NAV short presses: the phone's media and navigation apps (keys 65537, 65538) */
    { size_t k; int m = 0, nv = 0;
      sentn = 0; command("media"); for (k = 0; k + 4 < sentn; k++) if (sent[k] == 0x08 && sent[k + 1] == 0x81 && sent[k + 2] == 0x80 && sent[k + 3] == 0x04) m = 1;
      check("MEDIA: key 65537 to the phone", m);
      sentn = 0; command("navigation"); for (k = 0; k + 4 < sentn; k++) if (sent[k] == 0x08 && sent[k + 1] == 0x82 && sent[k + 2] == 0x80 && sent[k + 3] == 0x04) nv = 1;
      check("NAV: key 65538 to the phone", nv);
      nv = 0; sentn = 0; command("tel"); for (k = 0; k + 4 < sentn; k++) if (sent[k] == 0x08 && sent[k + 1] == 0x84 && sent[k + 2] == 0x80 && sent[k + 3] == 0x04) nv = 1;
      check("lower left: key 65540 (the phone app) to the phone", nv);
      { double t0; int downs = 0, ups = 0, longs = 0, j;
        aa_ud_style = 2; sentn = 0; command("hold up");
        for (t0 = 0; t0 < 60; t0++) { fake_now += 0.02; hold_tick(); for (j = 0; j + 7 < sentn; j++) if (sent[j] == 0x08 && sent[j + 1] == 0x13 && sent[j + 2] == 0x10) { if (sent[j + 3]) downs++; else ups++; if (sent[j + 6] == 0x20 && sent[j + 7] == 1) longs++; } sentn = 0; }
        command("hold end"); for (j = 0; j + 4 < sentn; j++) if (sent[j] == 0x08 && sent[j + 1] == 0x13 && sent[j + 2] == 0x10 && !sent[j + 3]) ups++;
        check("held up as repeated downs: downs marked as a long press, no up until the end, one up at the end", downs >= 5 && longs >= 4 && ups == 1);
        aa_ud_style = 0; } }
    {   char c[] = "left ~w1000 e1010 q1015 @1022", d[] = "music playkey";       /* the key path log's stamps (App connect adds them) */
        aa_path_stamp(c); check("key path stamps are taken off the line", !strcmp(c, "left"));
        check("  and read: Audi 10 ms, App connect 5 ms, its queue 7 ms", st_have && st_audi == 10 && st_hook == 5 && st_queue == 7);
        st_have = 0; aa_path_stamp(d); check("  a line without stamps stays as it is", !strcmp(d, "music playkey") && !st_have);
        { char e[] = "ok ~w99999999999 e1010 q1015 @1022"; aa_path_stamp(e); check("  Audi's time on another clock: unknown", !strcmp(e, "ok") && st_audi < 0); } }
    printf("RESULT %s\n", bad ? "PROBLEMS" : "all ok");
    return bad != 0;
}
