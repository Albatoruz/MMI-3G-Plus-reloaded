/* Offline check of the turn-by-turn lines and the driving status (no phone, no USB): navtest.exe -> "RESULT all ok" */
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include "../aa_session.c"

static char got[16][200]; static int ngot, bad;
static unsigned char sent[8192]; static size_t sentn; static int sentch, sentid;
void aa_log(const char *f, ...) { (void)f; }
uint64_t aa_mono_us(void) { return 0; }
double aa_uptime(void) { return 0; }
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
    printf("RESULT %s\n", bad ? "PROBLEMS" : "all ok");
    return bad != 0;
}
