/* aa-bt: the MMI's OWN Bluetooth announces Android Auto and tells the phone the Wi-Fi (TRIAL, memory only).
 *   aa-bt PID [seconds] [device]   stdin: network name, password, access point address (one per line; never printed)
 *   aa-bt PID undo                 only puts the pointers back
 * Uses Audi's cordless handset service (SPPCRD): in the memory of PSSBSSProcess two pointers lead to our own copies of the
 * service number (Android Auto's) and of the "reject" order (one letter changed, so Audi's phone program can't turn the phone
 * away). Everything is checked first and put back at the end; a restart of the MMI also undoes them. No file is touched. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#ifdef __QNXNTO__
#include <devctl.h>
#include <sys/procfs.h>
#include <sys/mman.h>
#else
#include <io.h>
#define alarm(n) ((void)(n))
#endif
#ifndef O_BINARY
#define O_BINARY 0
#endif
#define ME "AABT"

static const unsigned char OLD_ID[17] = "\xcc\xc7\xdb\x80\x79\xe2\x11\xd9\x96\x69\x08\x00\x20\x0c\x9a\x66";
static const unsigned char AA_ID[17]  = "\x4d\xe1\x7a\x00\x52\xcb\x11\xe6\xbd\xf4\x08\x00\x20\x0c\x9a\x66";
#define REJ "CALL BSS_GAP_ServiceReject:%d BSS_SPPCRD_Reject address='%s' ;"
#define REX "CALL BSS_GAP_ServiceReject:%d BSS_SPPCRD_Rejecx address='%s' ;"
#define AT_ID   0x153993      /* offsets in libbssservice.so K0942_4: service number, its record, reject text, */
#define AT_REC  0x153990
#define AT_REJ  0x11b5c8
#define P_REC   0x15f834      /* the pointers to record and text, */
#define P_REJ   0x15e308
#define REJ2 "CALL BSS_GAP_ServiceReject:%d BSS_BTHS_Reject address='%s' ;"
#define REX2 "CALL BSS_GAP_ServiceReject:%d BSS_BTHS_Rejecx address='%s' ;"
#define AT_REJ2 0x11b65c     /* the handset's other name (BTHS): its reject text and pointer */
#define P_REJ2  0x15e320
#define AT_ROOM 0x1f2e00      /* and unused space behind the library's data (it ends at 0x1f21a0, the page at 0x1f3000) */
#define ROOM    192      /* record at +0, SPPCRD text at +32, BTHS text at +112 */

static volatile int stop; static int as = -1, dev_r = -1, dev_w = -1, callno, handle, bths, linked, reading, writing; static unsigned base; static time_t t0, t_end;
static const char *svc = "SPPCRD"; static int cur; static char pend_addr[48];   /* which of the two names the phone came in on */
/* TEST (2026-12-28, issue 3): BTHS is never opened and the phone is accepted on SPPCRD's own handle. On cars whose Bluetooth handset
   holds BTHS, BTHS never opens; if the phone still knocks without it, this way works on every car. Switched on by the file
   /mnt/efs-persist/mmi3gplus/aa-bt-sppcrd (or AABT_SPPCRD_ONLY for the PC test); without it nothing changes. */
static int sppcrd_only(void)
{
    static int v = -1; const char *f = getenv("AABT_SPPCRD_FILE"); struct stat st;
    if (v < 0) v = getenv("AABT_SPPCRD_ONLY") || !stat(f ? f : "/mnt/efs-persist/mmi3gplus/aa-bt-sppcrd", &st);
#ifdef AABT_SPPCRD_TEST
    /* the test build for other cars (Discord / issue 3): SPPCRD only by itself; the file aa-bt-bths switches the old way back */
    if (!getenv("AABT_SPPCRD_ONLY")) v = stat("/mnt/efs-persist/mmi3gplus/aa-bt-bths", &st) != 0;
#endif
    return v;
}
/* TEST4 (2026-12-28, issue 3): on some cars Audi's Bluetooth has BTHS switched off (its own service list says BSS_GAP_FALSE), and
   then BTHS never opens and the phone never knocks. We switch it on in memory (BSS_GAP_EnabledServicesSet, nothing is saved: an MMI
   restart undoes it), then go the usual way. The file /mnt/efs-persist/mmi3gplus/aa-bt-no-enable leaves it alone. */
static int svc_state = -1;   /* BTHS in the car's list: -1 not asked yet, 0 off, 1 on, 2 not in the list / unknown */
static int enabling;         /* 1 while our switch-on request runs */
static int may_enable(void)
{
    struct stat st; const char *f = getenv("AABT_NOENABLE_FILE");
    return stat(f ? f : "/mnt/efs-persist/mmi3gplus/aa-bt-no-enable", &st) != 0;
}
/* LAB (2026-12-29, the user's car): two more switch files, memory only, for finding a way that needs no BTHS slot.
   aa-bt-term-on: switch SPPCRD's own server (SPPCRD_TERM) on before Android Auto is offered.
   aa-bt-bths-off: switch BTHS off before it is offered (the car then acts like one without a free BTHS slot).
   With either file the car's list is read first, the change is made, the list is read again, then the usual start. */
static int labf(const char *env, const char *name)
{
    struct stat st; char p[128]; const char *f = getenv(env);
    if (!f) { sprintf(p, "/mnt/efs-persist/mmi3gplus/%s", name); f = p; }
    return stat(f, &st) == 0;
}
/* Read only: the RFCOMM channel byte of each service record in Audi's Bluetooth library (K0942_4 offsets, found with the
   library's relocations 2026-12-29). 99 / 165 are the library's placeholders, filled in when a service is registered.
   Comparing ours (SPPCRD's record) with the handset's shows which listening server the phone's Android Auto link reaches. */
static void say(const char *a, const char *b); static int mem(int wr, unsigned at, void *b, int n);
static void log_channels(const char *when)
{
    static const struct { unsigned at; const char *name; } r[] = {
        { 0x15f82d, "ours (SPPCRD record)" }, { 0x15fb35, "handset 143dd5d0" }, { 0x15f89d, "headset 1112" },
        { 0x15fc19, "serial 1101" }, { 0x15f8f5, "record 1101b" }, { 0, 0 } };
    char t[300]; int i, k = 0; unsigned char c;
    k += sprintf(t + k, "LAB channels %s:", when);
    for (i = 0; r[i].at; i++) k += mem(0, r[i].at, &c, 1) ? sprintf(t + k, " %s ?", r[i].name) : sprintf(t + k, " %s %u,", r[i].name, c);
    say(t, "");
}
static int term_on(void) { return labf("AABT_TERMON_FILE", "aa-bt-term-on"); }
static int bths_off(void) { return labf("AABT_BTHSOFF_FILE", "aa-bt-bths-off"); }
static int lab_step;   /* the start: 1 the car's list asked; 2 a change asked; 3 the list asked again; 4 done (Android Auto offered) */
static int pre_kind;   /* the change of step 2: 1 the lab files, 2 switching BTHS on (TEST5: before the offer, not after it as in test4) */
static time_t pre_deadline;
/* TEST5 (2026-12-29): our record gets its channel when Android Auto is offered (SPPCRD_Open). In cars where BTHS is on from the start that is
   channel 1, where BTHS listens, and the phone knocks there (the user's car, lab). Test4 switched BTHS on only after the offer, so our record
   may have got no listening channel (a tester: BTHS opened, no knock). So the list is read first, BTHS switched on if off, then offered. */
static void call(const char *what);
/* TEST6 (2026-12-29): after one good start the phone tries Android Auto from the moment Bluetooth comes up at every start,
   and the switch-on at 3.5 minutes was refused (a tester). So: (1) an EARLY run ("aa-bt PID SECONDS early", from aa-start as
   soon as Audi's Bluetooth program is up) only switches BTHS on, retrying every 10 s, and offers nothing; (2) the normal
   run retries a refused switch-on every 20 s and then offers Android Auto again; (3) Audi's own error lines are logged. */
static int early;                 /* 1 = the early run: switch BTHS on, nothing else */
static time_t enable_again; static int enable_tries, reoffer;
static int retry_s(int d) { const char *v = getenv("AABT_RETRY"); return v ? atoi(v) : d; }   /* the variable: for the PC test only */
static void masked(const char *what, const char *s);
static void slog_lines(void)
{   /* the last lines of Audi's system log about the switch-on, addresses hidden by masked() */
#ifdef __QNXNTO__
    static char keep[16][300]; int k = 0, i; char l[300]; FILE *f = popen("sloginfo 2>/dev/null", "r");
    if (!f) return;
    while (fgets(l, sizeof l, f))
        if (strstr(l, "EnabledService") || strstr(l, "BDM_") || strstr(l, "bths") || strstr(l, "BTHS") || strstr(l, "btser") || strstr(l, "historyOpen"))
            { l[strcspn(l, "\r\n")] = 0; strcpy(keep[k++ % 16], l); }
    pclose(f);
    if (!k) { say("Audi's log has no lines about it", ""); return; }
    for (i = k > 16 ? k - 16 : 0; i < k; i++) masked("Audi's log: ", keep[i % 16]);
#endif
}
/* TEST7 (2026-12-30): after one good start the car refused the switch-on at every later start (two testers), while a
   new pairing made it work once again. A new pairing clears the car's saved connection history; a good start adds "this phone,
   BTHS" to it. So in cars where BTHS is off from the start (no Audi handset there: any BTHS entry is ours), the BTHS entries are
   removed from the history before BTHS is switched on. Other entries (calls, music) are left alone.
   Results (2026-12-30): in one tester's car the history held no BTHS entry and the early switch-on (about 1.5 min after the MMI
   starts) worked at every start. In another the first start found one BTHS entry, removed it, and the switch-on was still refused
   for that whole start; the next starts had no entry and worked. So an entry at power-on blocks the switch-on, and removing it
   helps from the next start on. */
static int hist_next;   /* the lab_step to go on with after the history: 2 the first switch-on, 5 a later try, 0 only the clean-up */
/* TEST8 (2026-12-30): a cold start failed again (a tester's A6 C7, as a tester's first start) with one BTHS entry in the history at
   power-on; the start before had ended with the car switched off while our Bluetooth link to the phone was open. So in cars where
   BTHS was off at the start (the early run or the normal run switched it on; marker file in memory), the history is read after
   each join and every minute while running, and BTHS entries are removed at once, so none is left when the car is switched off. */
static int was_off; static time_t clean_at; static int clean_seen = -1;
static const char *wasoff_path(void) { const char *f = getenv("AABT_WASOFF_FILE"); return f ? f : "/fs/tmpfs/aa/aa-bt-was-off"; }
static void mark_was_off(void) { FILE *g; was_off = 1; if (!clean_at) clean_at = time(0) + 60; if ((g = fopen(wasoff_path(), "w"))) { fputs("1\n", g); fclose(g); } }
static void start_hist(int next) { hist_next = next; say("reading the car's connection history first", ""); call("BSS_GAP_ConnectionHistoryGet"); }
static void enable_now(void) { pre_deadline = time(0) + 10; lab_step = hist_next; call("BSS_GAP_EnabledServicesSet enable_list={ BSS_GAP_TRUE } service_list={ 'BTHS' }"); }
static void on_history(const char *m, int ok)
{   /* address_list={ 'a', 'b' } service_list={ 'HFPGW', 'BTHS' }: the n-th address belongs to the n-th service */
    static char adr[40][24], svcn[40][24]; int na = 0, ns = 0, i, gone = 0; const char *p; char t[100];
    if (ok) {
        for (p = strstr(m, "address_list={"); p && na < 40 && (p = strchr(p, '\'')); ) { const char *q = strchr(p + 1, '\''); if (!q || q > strstr(m, "service_list={")) break; snprintf(adr[na++], 24, "%.*s", (int)(q - p - 1), p + 1); p = q + 1; }
        for (p = strstr(m, "service_list={"); p && ns < 40 && (p = strchr(p, '\'')); ) { const char *q = strchr(p + 1, '\''); if (!q || (strchr(p, '}') && q > strchr(p, '}'))) break; snprintf(svcn[ns++], 24, "%.*s", (int)(q - p - 1), p + 1); p = q + 1; }
    }
    if (hist_next == 0) {                          /* the clean-up while running: quiet unless something changes */
        int n = ok ? (na < ns ? na : ns) : -1;
        for (i = 0; i < na && i < ns; i++) if (!strcmp(svcn[i], "BTHS")) { char q[120]; sprintf(q, "BSS_GAP_ConnectionHistoryEntryRemove address='%s' service='BTHS'", adr[i]); call(q); gone++; }
        if (gone || n != clean_seen) { sprintf(t, "TEST8 history check: %d entries, %d BTHS entries removed", n, gone); say(t, ""); }
        clean_seen = n - gone; return;
    }
    sprintf(t, "connection history: %d entries", ok ? (na < ns ? na : ns) : -1); say(t, "");
    for (i = 0; i < na && i < ns; i++) {
        if (strcmp(svcn[i], "BTHS")) continue;
        { char q[120]; sprintf(q, "BSS_GAP_ConnectionHistoryEntryRemove address='%s' service='BTHS'", adr[i]); call(q); gone++; }
    }
    sprintf(t, gone ? "RESULT: %d BTHS entries removed from the history (left from an earlier Android Auto start)" : "no BTHS entries in the history", gone); say(t, "");
    if (early || hist_next == 5 || hist_next == 2) { char n[64]; sprintf(n, "switching BTHS on, try %d", enable_tries); say(n, ""); enable_now(); }
}
static void offer(const char *why) { lab_step = 4; say(why, ""); call("BSS_SPPCRD_Open"); }
/* the list answer: enable_list={ A, B, ... } service_list={ 'X', 'Y', ... }; the n-th flag belongs to the n-th name */
static int bths_flag(const char *m)
{
    const char *e = strstr(m, "enable_list={"), *l = strstr(m, "service_list={"); int i, n = -1;
    if (!e || !l) return 2;
    l += 14;
    for (i = 0; *l && *l != '}'; ) {
        if (*l == '\'') { const char *q = strchr(l + 1, '\''); if (!q) return 2; if (q - l - 1 == 4 && !strncmp(l + 1, "BTHS", 4)) { n = i; break; } i++; l = q + 1; }
        else l++;
    }
    if (n < 0) return 2;
    e += 13;
    for (i = 0; *e && *e != '}'; i++) {
        while (*e == ' ' || *e == ',') e++;
        if (i == n) return !strncmp(e, "BSS_GAP_TRUE", 12) ? 1 : !strncmp(e, "BSS_GAP_FALSE", 13) ? 0 : 2;
        while (*e && *e != ',' && *e != '}') e++;
    }
    return 2;
}
static void on_sig(int s) { (void)s; stop = 1; }
static void on_wake(int s) { (void)s; }      /* SIGALRM only wakes the read up (housekeeping, time limit); it must never stop us */
/* the diary on the flash (see aa-hu): only the important lines, so that they survive a restart */
static void say(const char *a, const char *b)
{
    static const char *const keep[] = { "RESULT", "MMI clock", "has settled", "talk ended", "dropping", "did not call", "failed", "session has ended", "PROBLEM", "back as before", "TEST", "LAB", 0 };
    const char *d = getenv("AABT_DIARY"); int i; FILE *f; struct stat st; time_t now = time(0); struct tm *c;
    printf("%4d s  %s%s\n", (int)(now - t0), a, b);
    if (!d) d = "/mnt/efs-persist/mmi3gplus/aa-diary.log";
    for (i = 0; keep[i] && !strstr(a, keep[i]); i++) ;
    if (!keep[i] || !*d) return;
    if (!stat(d, &st) && st.st_size > 16384) { char old[300]; snprintf(old, sizeof old, "%.290s.1", d); remove(old); rename(d, old); }
    if ((f = fopen(d, "a")) == 0) return;
    c = gmtime(&now);
    fprintf(f, "%02d:%02d:%02d aa-bt %6d %.120s%.60s\n", c ? c->tm_hour : 0, c ? c->tm_min : 0, c ? c->tm_sec : 0, (int)(now - t0), a, b);
    fclose(f);
}

static int mem(int wr, unsigned at, void *b, int n)
{
    if (lseek(as, (long)(base + at), SEEK_SET) == -1) return -1;
    return (wr ? write(as, b, n) : read(as, b, n)) == n ? 0 : -1;
}
/* Audi's texts lie in read-only memory. Two pointers in writable memory lead to them: we lead those to our own copies in unused space. */
static int swap(unsigned at, unsigned from, unsigned to)      /* 1 = put, 0 = already so, -1 = something unexpected (nothing written) */
{
    unsigned x = 0; from += base; to += base;
    if (mem(0, at, &x, 4)) return -1;
    if (x == to) return 0;
    if (x != from) { printf("+%x is not what we expect\n", at); return -1; }
    errno = 0; if (mem(1, at, &to, 4)) { printf("write at +%x refused: %d %s\n", at, errno, strerror(errno)); return -1; }
    if (mem(0, at, &x, 4) || x != to) { printf("write at +%x had no effect\n", at); return -1; }
    return 1;
}
static void fill(unsigned char *b) { memset(b, 0, ROOM); memcpy(b, "\x35\x11\x1c", 3); memcpy(b + 3, AA_ID, 16); strcpy((char *)b + 32, REX); strcpy((char *)b + 112, REX2); }
static int put(void)
{
    unsigned char b[ROOM], w[ROOM], z[ROOM]; unsigned r = 0, j = 0, j2 = 0; memset(z, 0, ROOM); fill(w);
    if (mem(0, AT_REC, b, 19) || memcmp(b, "\x35\x11\x1c", 3) || memcmp(b + 3, OLD_ID, 16) || mem(0, AT_REJ, b, sizeof REJ) || memcmp(b, REJ, sizeof REJ) || mem(0, AT_REJ2, b, sizeof REJ2) || memcmp(b, REJ2, sizeof REJ2)) { printf("Audi's texts are not where expected\n"); return -1; }
    if (mem(0, P_REC, &r, 4) || mem(0, P_REJ, &j, 4) || mem(0, P_REJ2, &j2, 4) || (j2 != base + AT_REJ2 && j2 != base + AT_ROOM + 112) || (r != base + AT_REC && r != base + AT_ROOM) || (j != base + AT_REJ && j != base + AT_ROOM + 32)) { printf("the pointers are not what we expect\n"); return -1; }
    if (mem(0, AT_ROOM, b, ROOM) || (memcmp(b, z, ROOM) && memcmp(b, w, ROOM))) { printf("the unused space is not empty\n"); return -1; }
    errno = 0; if (mem(1, AT_ROOM, w, ROOM) || mem(0, AT_ROOM, b, ROOM) || memcmp(b, w, ROOM)) { printf("unused space: %d %s\n", errno, strerror(errno)); return -2; }
    return swap(P_REJ, AT_REJ, AT_ROOM + 32) < 0 || swap(P_REJ2, AT_REJ2, AT_ROOM + 112) < 0 || swap(P_REC, AT_REC, AT_ROOM) < 0 ? -2 : 0;
}
static int undo(void)
{
    unsigned char b[ROOM], w[ROOM]; int x = swap(P_REC, AT_ROOM, AT_REC), y = swap(P_REJ, AT_ROOM + 32, AT_REJ), y2 = swap(P_REJ2, AT_ROOM + 112, AT_REJ2), z = 0;
    if (x < 0 || y < 0 || y2 < 0) { say("PROBLEM: could not put the pointers back; restart the MMI", ""); return 1; }
    sleep(1); fill(w); if (!mem(0, AT_ROOM, b, ROOM) && !memcmp(b, w, ROOM)) { memset(b, 0, ROOM); z = mem(1, AT_ROOM, b, ROOM); }
    say(z ? "Audi's pointers are back (our copy stays until a restart)" : "everything is back as before", ""); return 0;
}
static int find(const char *pid)
{
#ifdef __QNXNTO__
    static procfs_mapinfo m[2048]; char path[64]; int n = 0, i, e, hit = 0; unsigned char b[16]; unsigned good = 0;
    sprintf(path, "/proc/%d/as", atoi(pid));
    if ((as = open(path, O_RDWR)) < 0) { printf("open %s: %s\n", path, strerror(errno)); return 1; }
    if ((e = devctl(as, DCMD_PROC_MAPINFO, m, sizeof m, &n)) != 0) { printf("mapinfo: %s\n", strerror(e)); return 1; }
    if (n > 2048) n = 2048;
    for (i = 0; i < n; i++) {
        if (m[i].flags & MAP_PHYS || m[i].size < AT_ID + 16) continue;
        base = (unsigned)m[i].vaddr;
        if (!mem(0, AT_ID, b, 16) && !memcmp(b, OLD_ID, 16)) { hit++; good = base; }
    }
    base = good;
    if (hit != 1) { printf("the place was found %d times, not once: nothing changed\n", hit); return 1; }
    return 0;
#else
    if ((as = open(pid, O_RDWR | O_BINARY)) < 0) return 1;      /* PC test: a copy of the library file */
    return 0;
#endif
}

static void masked(const char *what, const char *s)
{   /* prints a message with every Bluetooth address hidden */
    static char b[700]; int i, k = 0;
    for (i = 0; s[i] && k < (int)sizeof b - 20; i++) {
        int j = 0; while (j < 17 && s[i + j] && (j % 3 == 2 ? s[i + j] == ':' : isxdigit((unsigned char)s[i + j]))) j++;
        if (j == 17) { memcpy(b + k, "(address)", 9); k += 9; i += 16; continue; }
        j = 0; while (j < 12 && isxdigit((unsigned char)s[i + j])) j++;
        if (j == 12 && !isxdigit((unsigned char)s[i + 12]) && (i == 0 || !isxdigit((unsigned char)s[i - 1]))) { memcpy(b + k, "(address)", 9); k += 9; i += 11; }
        else b[k++] = s[i];
    }
    b[k] = 0; say(what, b);
}
static int soft;   /* 1 = a refused message is only reported (accept tries) */
static int order_ok(const char *s);
static void order_fd(int fd, const char *s) { if (write(fd, s, strlen(s)) != (int)strlen(s)) say("Audi's Wi-Fi service refuses a message", ""); }
static void order(const char *s) { if (!order_ok(s) && !soft) stop = 1; }
static int order_ok(const char *s)
{
    int n = strlen(s), r, e;
    if (strstr(s, "BTHS")) {     /* never the data: message 3 holds the Wi-Fi password */
        const char *d = strstr(s, "data=");
        if (d) { char t[120]; snprintf(t, sizeof t, "%.*s data=(%d hex digits, not shown)", (int)(d - s) < 90 ? (int)(d - s) : 90, s, (int)strlen(d) - 8); masked("sending: ", t); }
        else masked("sending: ", s);
    }
    r = write(dev_w, s, n); e = errno;
    if (r != n) { char t[80]; sprintf(t, "%d of %d, errno %d ", r, n, e); masked("the Bluetooth device refuses a message: ", t); say("  reason: ", strerror(e)); return 0; }
    return 1;
}
/* main part and the housekeeping thread both send: one message at a time */
static pthread_mutex_t wm = PTHREAD_MUTEX_INITIALIZER;
static void call(const char *what) { static char q[2600]; pthread_mutex_lock(&wm); sprintf(q, "CALL " ME ":%d %s ;", ++callno, what); order(q); pthread_mutex_unlock(&wm); }
static void call_soft(const char *what) { static char q[2600]; pthread_mutex_lock(&wm); sprintf(q, "CALL " ME ":%d %s ;", ++callno, what); soft = 1; order(q); soft = 0; pthread_mutex_unlock(&wm); }

static int put_txt(unsigned char *o, int f, const char *s) { int n = strlen(s); o[0] = f << 3 | 2; o[1] = n; memcpy(o + 2, s, n); return n + 2; }
static struct { unsigned char b[512]; int n; } outq[8]; static int q_n;
static void pump(void)
{
    static char s[1200]; int i, k;
    if (!linked || writing || !q_n) return;
    k = sprintf(s, "BSS_%s_Write handle=%d codec=CODEC_HEX data='", svc, cur);
    for (i = 0; i < outq[0].n; i++) k += sprintf(s + k, "%02X", outq[0].b[i]);
    strcpy(s + k, "'"); writing = 1; call(s);
    memmove(outq, outq + 1, sizeof outq - sizeof outq[0]); q_n--;
}
static void send_msg(int type, const unsigned char *b, int n)
{
    static const char *N[] = { "?", "1 (where to call)", "2", "3 (the Wi-Fi)" };
    if (q_n == 8 || n > 500) return;
    outq[q_n].b[0] = n >> 8; outq[q_n].b[1] = n; outq[q_n].b[2] = 0; outq[q_n].b[3] = type; memcpy(outq[q_n].b + 4, b, n); outq[q_n++].n = n + 4;
    say("to phone: message ", type < 4 ? N[type] : "9 (answer to its test)"); pump();
}
static void want_read(void) { char s[80]; if (reading || !linked) return; reading = 1; sprintf(s, "BSS_%s_Read handle=%d codec=CODEC_HEX", svc, cur); call(s); }

static char wifi[3][72]; static unsigned char in[2048]; static int in_n;
static time_t t_joined;      /* when the phone last said it joined the Wi-Fi (0 = a session came since) */
static void from_phone(void)
{
    while (in_n >= 4) {
        int n = in[0] << 8 | in[1], t = in[2] << 8 | in[3], i, k; unsigned char o[300]; char s[80];
        if (n > 1500) { say("PROBLEM: the phone's data makes no sense", ""); in_n = 0; return; }
        if (in_n < n + 4) return;
        k = sprintf(s, "%d:", t); for (i = 0; i < n && i < 12; i++) k += sprintf(s + k, " %02x", in[4 + i]);
        say("from phone: message ", s);
        if (t == 2) { k = put_txt(o, 1, wifi[0]); k += put_txt(o + k, 2, wifi[1]); k += put_txt(o + k, 3, wifi[2]); memcpy(o + k, "\x20\x08\x28\x00", 4); send_msg(3, o, k + 4); }
        else if (t == 8) send_msg(9, in + 4, n > 500 ? 500 : n);
        else if (t == 6 && (n == 0 || (n == 2 && in[4] == 8 && !in[5]))) { say("RESULT: the phone JOINED the Wi-Fi", ""); t_joined = time(0); if (was_off) clean_at = time(0) + 5; }
        else if (t == 6) say("RESULT: the phone could NOT join the Wi-Fi", "");
        in_n -= n + 4; memmove(in, in + n + 4, in_n);
    }
}
static int field(const char *m, const char *name, char *o, int max)
{   /* name='text' or name=word */
    const char *p = m; int n = strlen(name), k = 0; char end;
    while ((p = strstr(p, name)) && !(p[n] == '=' && (p[-1] == ' ' || p[-1] == ','))) p += n;
    *o = 0; if (!p) return 0;
    p += n + 1; end = *p == '\'' ? *p++ : 0;
    while (*p && k < max - 1 && (end ? *p != end : !strchr(" ,;}", *p))) o[k++] = *p++;
    o[k] = 0; return 1;
}
static int form;   /* tries so far; the phone knocks again every few seconds and each knock is answered the same way */
static time_t bths_again; static int bths_tries;   /* BTHS did not open: tried again every 20 s, 30 times (issue 3: on a busy MMI it never
                                                     opened, and without it the phone never knocks) */
static int hfp_failed;                               /* the MMI's own hands-free link failed: told once in the log */
static time_t retry_at;    /* a failed accept is tried once more by itself: after a drop the first accept failed, the next one on the same channel
                              worked, and waiting for the phone's next knock cost a music pause (car, 2026-12-25) */
static void accept_next(void)
{   /* the one way that works (trial 2026-12-24): the knock comes as BTHS, accepted on BTHS's own handle, parameters separated by spaces */
    char s[160];
    if (sppcrd_only()) {
        if (handle <= 0) return;
        svc = "SPPCRD"; cur = handle; form++; retry_at = 0;
        sprintf(s, "BSS_SPPCRD_Connect handle=%d address='%.40s'", cur, pend_addr);
        { char t[60]; sprintf(t, "accept on SPPCRD (test), try %d", form); say(t, ""); }
        soft = 1; call(s); soft = 0; return;
    }
    if (bths <= 0) { if (bths == 0) { bths = -1; say("opening the other name (BTHS) to accept it", ""); call("BSS_BTHS_Open"); } return; }
    svc = "BTHS"; cur = bths; form++; retry_at = 0;
    sprintf(s, "BSS_BTHS_Connect handle=%d address='%.40s'", cur, pend_addr);
    { char t[40]; sprintf(t, "accept, try %d", form); say(t, ""); }
    soft = 1; call(s); soft = 0;
}
/* The phone's Wi-Fi session ended while our Bluetooth link stays: it would never knock again (car, 2026-12-24). Drop the link: it knocks and starts anew. */
static int saw_session, closed_in_session; static void lost(void);
static const char *flag_path(void) { const char *f = getenv("AABT_SESSION_FLAG"); return f ? f : "/fs/tmpfs/aa/wifi-session"; }
/* "wifi-ready" (written by aa-hu, its number inside) exists while aa-hu waits for the phone's call. After a session aa-hu starts again and needs
   about 20 s before it listens: a phone told to call in that time called nobody and then kept its link quiet for good (car, 2026-12-25). */
static const char *ready_path(void) { const char *f = getenv("AABT_READY_FLAG"); return f ? f : "/fs/tmpfs/aa/wifi-ready"; }
static int aa_listens(void)
{
    FILE *g = fopen(ready_path(), "r"); int pid = 0;
    if (!g) return 0;
    if (fscanf(g, "%d", &pid) != 1) pid = 0;
    fclose(g);
#ifndef _WIN32
    if (pid > 0 && kill(pid, 0) && errno == ESRCH) return 0;     /* left over from a crash */
#endif
    return 1;
}
static void drop_link(const char *why)
{
    char s[160]; say(why, "");
    sprintf(s, "BSS_%s_Disconnect handle=%d address='%.40s'", svc, cur, pend_addr);
    call_soft(s);          /* the main part sees Audi's DISCONNECTED and forgets the link */
}
static void housekeeping(void)
{
    static time_t ended, listens_since; static int retries;
    FILE *g = fopen(flag_path(), "r"); int now = g != 0, ready = aa_listens(); time_t t = time(0);
    if (g) fclose(g);
    if (!ready) listens_since = 0; else if (!listens_since) listens_since = t;
    if (lab_step == 6 && pre_deadline && t >= pre_deadline) { say("no answer about the history: switching BTHS on anyway", ""); enable_now(); return; }
    if (early) {
        if (enable_again && t >= enable_again) { enable_again = 0; lab_step = 1; pre_deadline = t + 10; call("BSS_GAP_SupportedServicesGet"); }
        else if (lab_step && lab_step < 4 && pre_deadline && t >= pre_deadline) { pre_deadline = t + 10; lab_step = 1; call("BSS_GAP_SupportedServicesGet"); }
        return;
    }
    if (was_off && clean_at && t >= clean_at && lab_step == 4) { clean_at = t + 60; hist_next = 0; call("BSS_GAP_ConnectionHistoryGet"); return; }
    if (enable_again && t >= enable_again && lab_step == 4 && svc_state == 0) {
        enable_again = 0; enable_tries++; lab_step = 6; pre_deadline = t + 10; start_hist(5); return;
    }
    if (lab_step && lab_step < 4 && pre_deadline && t >= pre_deadline) { offer("no answer from the car's Bluetooth about its services: offering Android Auto anyway"); return; }
    if (bths_again && t >= bths_again && bths == 0 && handle > 0) {
        char n[16]; bths_again = 0; bths_tries++; sprintf(n, "%d", bths_tries);
        say("opening the other name (BTHS) again, try ", n); bths = -1; call("BSS_BTHS_Open"); return;
    }
    if (retry_at && t >= retry_at && !linked && pend_addr[0] && handle > 0) { retry_at = 0; say("accepting once more (RESULT: second try without a new knock)", ""); accept_next(); return; }
    if (now) {
        static time_t since;
        if (!saw_session) since = t;
        saw_session = 1; ended = 0; t_joined = 0; retries = 0;
        /* closing the link once the session runs, as the open dongle does, was tried: this phone then knocked every 6 s and paused its music
           each time (car, 2026-12-25). The link stays open; only with AABT_CLOSE_LINK set (tests) it is closed. */
        if (getenv("AABT_CLOSE_LINK") && !closed_in_session && linked && cur > 0 && pend_addr[0] && t - since >= 5) {
            closed_in_session = 1;
            drop_link("the Wi-Fi session runs: closing our Bluetooth link for it, as a dongle does (RESULT: closed after the start)");
        }
        return;
    }
    closed_in_session = 0;
    if (saw_session && linked && cur > 0 && pend_addr[0]) {
        if (!ended) ended = t;
        if (!ready && t - ended < 60) return;          /* first let Android Auto listen again, then the phone may knock */
        saw_session = 0; ended = 0; t_joined = 0;
        drop_link(ready ? "the Wi-Fi session has ended and Android Auto listens again: dropping our Bluetooth link, the phone will knock again"
                        : "the Wi-Fi session has ended, no sign of Android Auto listening after 60 s: dropping our Bluetooth link anyway");
        return;
    }
    if (saw_session && !linked) { saw_session = 0; ended = 0; }
    /* the phone joined the Wi-Fi but its call did not come (nobody listened then): let it start again, a few times at most */
    if (!saw_session && linked && t_joined && ready && cur > 0 && pend_addr[0] && retries < 5
        && t - (t_joined > listens_since ? t_joined : listens_since) >= 20) {
        retries++; t_joined = 0;
        drop_link("the phone joined the Wi-Fi but did not call Android Auto: dropping our Bluetooth link so that it starts again");
    }
}
/* No timer signal: a read waiting at Audi's Bluetooth device does not survive one (it ended aa-bt after 2 s, car 2026-12-24). A thread looks instead. */
static void *hk_thread(void *a)
{   /* the stop signals go to the main thread only: caught here they set stop, but the main thread went on waiting in read()
     * for the next Bluetooth message, so aa-bt did not end on kill -TERM (issue 3) */
#ifndef _WIN32
    sigset_t m; sigemptyset(&m); sigaddset(&m, SIGTERM); sigaddset(&m, SIGINT); sigaddset(&m, SIGHUP); sigaddset(&m, SIGALRM);
    pthread_sigmask(SIG_BLOCK, &m, 0);
#endif
    while (!stop) { sleep(2); if (!stop) housekeeping(); }
    return a;
}
static void lost(void) { linked = reading = writing = q_n = in_n = 0; }

static void message(char *m)
{
    static char a[5000]; char e[80], h[8]; int ok;
    if (strstr(m, "EVNT") == m) {
        if (strstr(m, "BSS_GAP_SERVICE_REQUEST ")) {
            field(m, "service", e, sizeof e); say("the phone asks for service ", e);
            if (!field(m, "address", a, 40) || strlen(a) < 12) return;
            if (strcmp(e, "BTHS") && !(sppcrd_only() && (!strcmp(e, "SPPCRD") || !strcmp(e, "SPPCRD_TERM")))) return;   /* the phone's Android Auto always knocks as BTHS (car, 2026-12-24) */
            {   /* TEST5: Audi's own Bluetooth handset knocks as BTHS too; answered by us, it could not connect (the user's car, 2026-12-29).
                   Its name has AUDI_BTHS (green menu): that knock is left to Audi. The name itself is never written to the log. */
                char nm[80]; field(m, "name", nm, sizeof nm);
                if (strstr(nm, "AUDI_BTHS") || strstr(nm, "Audi_BTHS") || strstr(nm, "BTHS")) { say("an Audi handset asks: left to Audi (RESULT: handset not touched)", ""); return; }
            }
            {   /* Apple CarPlay runs (the start script's file carplay-running): Android Auto is closed meanwhile, the knock is left alone */
                const char *cf = getenv("AABT_CARPLAY_FLAG"); struct stat cs;
                if (!stat(cf ? cf : "/fs/tmpfs/aa/carplay-running", &cs)) { say("Apple CarPlay runs: the knock is left alone (Android Auto is closed meanwhile)", ""); return; }
            }
            if (sppcrd_only()) say("RESULT (test): the phone knocked without BTHS open, as ", e);
            { static int once; if (!once++) log_channels("at the first knock"); }
            if (handle <= 0) { say("not offered right now: not answered", ""); return; }
            {   const char *h = getenv("AABT_HOLD_FLAG"); FILE *g = fopen(h ? h : "/fs/tmpfs/aa/mmi-starting", "r"); static int held;
                if (g) {         /* the MMI's own start-up still runs: a connection now broke once or twice (car, 2026-12-25); the phone knocks again later */
                    fclose(g); held++;
                    say(held == 1 ? "the MMI is still starting: the phone's knock is not answered yet (RESULT: waiting for one clean connection)"
                                  : "the MMI is still starting: knock not answered yet", "");
                    return;
                }
                if (held) { say("the MMI has settled: this knock is answered", ""); held = 0; }
            }
            /* during a running session too: the full start again. Refused, a link without a start, or no offer: the phone tried again every 5-30 s,
               and each try paused its music (car, 2026-12-24). With the full start it answers "joined" and leaves the link alone; the session goes on. */
            {   FILE *g = fopen(flag_path(), "r");
                if (g) {
                    fclose(g);
                    if (closed_in_session) { say("a Wi-Fi session runs and we closed our link: this knock is not answered, the session goes on (RESULT: knock during the session)", ""); return; }
                    say("a Wi-Fi session runs: the full start again (the phone is already on the Wi-Fi)", "");
                } }
            strcpy(pend_addr, a);
            accept_next();
        } else if (strstr(m, "BSS_SPPCRD_DISCONNECTED") || strstr(m, "BSS_BTHS_DISCONNECTED")) { field(m, "reason", e, sizeof e); say("Bluetooth talk ended: ", e); lost(); }
        else if (strstr(m, "BSS_GAP_SERVICE_REQUEST_")) { field(m, "service", e, sizeof e);
            if (strstr(m, "_ERROR") && strstr(e, "HFP") && !hfp_failed) { hfp_failed = 1;
                say("note: the MMI's own hands-free link to the phone failed. Wireless Android Auto starts only on a phone connected as a hands-free phone: check that calls work, and the green menu's TEL_Settings (HFP / BT activation)", ""); }
            say(strstr(m, "_ERROR") ? "service request failed: " : "service request finished: ", e); }
        return;
    }
    if ((strstr(m, "BTHS") || !strncmp(m, "ERR", 3)) && !strstr(m, "data=")) masked("got: ", m);
    if (strncmp(m, "RESP", 4) && strncmp(m, "ERR", 3) && !strstr(m, ME ":")) return;
    if (!field(m, "error", e, sizeof e)) field(m, "result", e, sizeof e);
    ok = strstr(e, "ERROR_NONE") != 0;
    if (strstr(m, "BSS_SPPCRD_Open")) {
        field(m, "handle", h, sizeof h); handle = atoi(h);
        if (!ok || handle < 1) { say("RESULT: Audi's program does not open the service: ", e); stop = 1; }
        else {
            say("RESULT: ANNOUNCED. The car now offers Android Auto over Bluetooth", "");
            log_channels("at the announcement");
            /* open the other name now: opened only at the first knock, accepting failed almost every time, and the phone's next knock came 20 s later */
            if (sppcrd_only()) say("TEST: SPPCRD only, BTHS is not opened (file aa-bt-sppcrd)", "");
            else if (svc_state < 0 || enabling) { if (!bths_again) bths_again = time(0) + 8; say("waiting for the car's list of Bluetooth services before opening BTHS", ""); }
            else if (bths == 0) { bths = -1; say("opening the other name (BTHS) now, for the first knock", ""); call("BSS_BTHS_Open"); }
        }
    } else if (strstr(m, "BSS_BTHS_Close")) { bths = 0; lost(); say("the other name (BTHS) closed", "");
    } else if (strstr(m, "BSS_SPPCRD_Close")) { handle = 0; say("Android Auto is not offered for now", "");
        if (reoffer) { reoffer = 0; bths = bths > 0 ? bths : 0; offer("offering Android Auto again (BTHS is on now)"); }
    } else if (strstr(m, "BSS_BTHS_Open")) {
        field(m, "handle", h, sizeof h);
        if (!ok || atoi(h) < 1) {
            say("the other name (BTHS) does not open: ", e); bths = 0;
            if (handle > 0 && bths_tries < 30) { const char *v = getenv("AABT_BTHS_AGAIN"); bths_again = time(0) + (v ? atoi(v) : 20);   /* the variable: for the PC test only */
                say("trying to open it again in 20 s (the phone knocks only once it is open)", ""); }
            else if (bths_tries >= 30) say("RESULT: BTHS never opened in 10 minutes: no wireless Android Auto this time (see TESTERS.md, wireless)", "");
            return;
        }
        bths = atoi(h); say("the other name (BTHS) is open", ""); bths_again = 0;
        if (pend_addr[0]) accept_next();
    } else if (strstr(m, "BSS_SPPCRD_Connect") || strstr(m, "BSS_BTHS_Connect")) {
        if (!ok) {
            say("accepting failed: ", e);
            if (!retry_at && form == 1 && pend_addr[0]) { retry_at = time(0) + 5; say("trying once more in 5 s", ""); }   /* 5 s: the phone often knocks again by itself within 1-2 s (car 2026-12-26), a new knock cancels this */
            return;
        }
        retry_at = 0;
        say("RESULT: the phone is CONNECTED to Android Auto's Bluetooth service", ""); form = 0;
        lost(); linked = 1; want_read();
        { unsigned char o[40]; int k = put_txt(o, 1, "192.168.1.1"); memcpy(o + k, "\x10\xa8\x29", 3); send_msg(1, o, k + 3); }
    } else if (strstr(m, "BSS_SPPCRD_Write") || strstr(m, "BSS_BTHS_Write")) { writing = 0; if (!ok) say("sending failed: ", e); pump(); }
    else if (strstr(m, "BSS_SPPCRD_Read") || strstr(m, "BSS_BTHS_Read")) {
        char *p; reading = 0; field(m, "data", a, sizeof a);
        for (p = a; isxdigit((unsigned char)p[0]) && isxdigit((unsigned char)p[1]); p += 2) { char x[3]; x[0] = p[0]; x[1] = p[1]; x[2] = 0; if (in_n < (int)sizeof in) in[in_n++] = strtol(x, 0, 16); }
        if (!ok) say("reading: ", e); else if (*p) say("PROBLEM: the data is not plain hex", "");
        from_phone(); if (ok) want_read();
    } else if (strstr(m, "RegisterEvents")) say("listening for requests: ", e);
    else if (strstr(m, "SupportedServicesGet") && (lab_step == 1 || lab_step == 3)) {
        masked(lab_step == 1 ? "Bluetooth services (RESULT: list): " : "Bluetooth services after the change (RESULT: list): ", m);
        svc_state = ok ? bths_flag(m) : 2;
        say(svc_state == 1 ? "BTHS is switched on in this car" : svc_state == 0 ? "RESULT: BTHS is switched OFF in this car's Bluetooth" : "BTHS: not in the list, going on as usual", "");
        if (early && lab_step == 1) {
            if (svc_state != 0) { say(svc_state == 1 ? "EARLY: BTHS is on, nothing to do (RESULT: early done)" : "EARLY: BTHS not in the list, nothing to do", ""); stop = 1; return; }
            pre_kind = 2; enable_tries++; say("EARLY: BTHS is off", ""); lab_step = 6; pre_deadline = time(0) + 10; start_hist(2); return;
        }
        if (lab_step == 1) {
            char q[200]; q[0] = 0;
            if (term_on() || bths_off()) {
                pre_kind = 1;
                if (term_on() && bths_off()) strcpy(q, "BSS_GAP_EnabledServicesSet enable_list={ BSS_GAP_TRUE, BSS_GAP_FALSE } service_list={ 'SPPCRD_TERM', 'BTHS' }");
                else if (term_on()) strcpy(q, "BSS_GAP_EnabledServicesSet enable_list={ BSS_GAP_TRUE } service_list={ 'SPPCRD_TERM' }");
                else strcpy(q, "BSS_GAP_EnabledServicesSet enable_list={ BSS_GAP_FALSE } service_list={ 'BTHS' }");
            } else if (svc_state == 0 && !sppcrd_only()) {
                if (may_enable()) { pre_kind = 2; enable_tries++;
                                    say("TEST5: switching BTHS on in memory before Android Auto is offered (an MMI restart undoes it)", "");
                                    lab_step = 6; pre_deadline = time(0) + 10; start_hist(2); return; }
                else say("not switching BTHS on (file aa-bt-no-enable)", "");
            }
            if (q[0]) { lab_step = 2; pre_deadline = time(0) + 10; call(q); return; }
        }
        offer(lab_step == 3 ? "offering Android Auto now (after the change)" : "offering Android Auto now");
        return;
    }
    else if (strstr(m, "ConnectionHistoryGet")) { on_history(m, ok); return; }
    else if (strstr(m, "ConnectionHistoryEntryRemove")) { say(ok ? "history entry removed" : "the history entry could not be removed: ", ok ? "" : e); return; }
    else if (strstr(m, "EnabledServicesSet") && lab_step == 5) {     /* a later try of the normal run */
        masked("switching BTHS on again: ", m); lab_step = 4;
        if (ok) { say("RESULT: BTHS SWITCHED ON (later try): offering Android Auto again", ""); svc_state = 1; enable_again = 0; mark_was_off();
                  if (handle > 0) { char q[60]; reoffer = 1; sprintf(q, "BSS_SPPCRD_Close handle=%d", handle); call(q); } else offer("offering Android Auto now"); }
        else { say("the car refused again: ", e); slog_lines(); if (enable_tries < 30) enable_again = time(0) + retry_s(20); else say("RESULT: BTHS could not be switched on in 10 minutes", ""); }
        return;
    }
    else if (strstr(m, "EnabledServicesSet") && lab_step == 2) {
        masked(pre_kind == 1 ? "LAB change: " : "switching BTHS on: ", m);
        if (pre_kind == 1) say(ok ? "RESULT: LAB change accepted" : "RESULT: LAB change refused: ", ok ? "" : e);
        else say(ok ? "RESULT: BTHS SWITCHED ON" : "RESULT: the car refused to switch BTHS on: ", ok ? "" : e);
        if (pre_kind == 2 && !ok) slog_lines();
        if (pre_kind == 2 && ok && !early) mark_was_off();
        if (early) {
            if (ok) { svc_state = 1; mark_was_off(); say("RESULT: early done", ""); stop = 1; return; }
            lab_step = 1; enable_again = time(0) + retry_s(10); return;          /* the list is asked again in 10 s */
        }
        if (pre_kind == 2 && !ok && enable_tries < 30) enable_again = time(0) + retry_s(20);
        lab_step = 3; pre_deadline = time(0) + 10; call("BSS_GAP_SupportedServicesGet"); return;
    }
    else if (strstr(m, "SupportedServicesGet")) {
        masked("Bluetooth services (RESULT: list): ", m);
        svc_state = ok ? bths_flag(m) : 2;
        say(svc_state == 1 ? "BTHS is switched on in this car" : svc_state == 0 ? "RESULT: BTHS is switched OFF in this car's Bluetooth" : "BTHS: not in the list, going on as usual", "");
        if (svc_state == 0 && may_enable() && !sppcrd_only() && !bths_off()) {
            enabling = 1; say("TEST4: switching BTHS on in memory (an MMI restart undoes it)", "");
            call("BSS_GAP_EnabledServicesSet enable_list={ BSS_GAP_TRUE } service_list={ 'BTHS' }"); return;
        }
        if (svc_state == 0 && !may_enable()) say("not switching BTHS on (file aa-bt-no-enable)", "");
        if (handle > 0 && bths == 0 && !sppcrd_only()) { bths_again = 0; bths = -1; say("opening the other name (BTHS) now, for the first knock", ""); call("BSS_BTHS_Open"); }
    } else if (strstr(m, "EnabledServicesSet")) {
        enabling = 0; masked("switching BTHS on: ", m);
        say(ok ? "RESULT: BTHS SWITCHED ON" : "RESULT: the car refused to switch BTHS on: ", ok ? "" : e);
        if (handle > 0 && bths == 0 && !sppcrd_only()) { bths_again = 0; bths = -1; say("opening the other name (BTHS) now, for the first knock", ""); call("BSS_BTHS_Open"); }
    }
    else { m[60] = 0; if (!strstr(m, "address")) say("other answer: ", m); }
}

/* The MMI's own hotspot: name and key from Audi's Wi-Fi service (/dev/scp_nws), access point address from ifconfig. Never printed. */
static int nws_value(const char *m, const char *name, char *o, int max)
{   /* name='x' or name={ 'x' } : the first quoted text after name= */
    const char *p = strstr(m, name), *q; int n;
    if (!p || !(p = strchr(p, '\'')) || !(q = strchr(p + 1, '\''))) return 0;
    n = (int)(q - p - 1); if (n < 1 || n >= max) return 0;
    memcpy(o, p + 1, n); o[n] = 0; return 1;
}
static int nws_n;   /* what was read stays until used: two answers may arrive in one read */
static int nws_read(int rd, char *buf, int size, const char *want)
{   /* 1 = the answer that contains want has arrived (and ends with ;) */
    int r, i; char *p;
    for (;;) {
        buf[nws_n] = 0;
        if ((p = strstr(buf, want)) && strchr(p, ';')) return 1;
        if (nws_n > size - 200) nws_n = 0;
        if ((r = read(rd, buf + nws_n, size - 1 - nws_n)) <= 0) return 0;
        for (i = nws_n; i < nws_n + r; i++) if (!buf[i]) buf[i] = ' ';
        nws_n += r;
    }
}
static int own_wifi(const char *dev, const char *answers)
{
    static char buf[8192]; char *p; int fd, rd, ok = 0; nws_n = 0;
    if ((fd = open(dev, O_RDWR)) < 0) return 0;
    rd = answers ? open(answers, O_RDONLY) : fd;
    if (rd < 0) { close(fd); return 0; }
    order_fd(fd, "CTRL REGS AABTNWS GCF_Version='1.0' INFO='Android Auto' VERSION='1.0' CONFIG={ };");
    order_fd(fd, "CTRL REGA AABTNWS ADDR=AABTNWS ;"); order_fd(fd, "CTRL REGF AABTNWS ;");
    order_fd(fd, "CALL AABTNWS:1 NWS_IEEE80211_getSSID interface='uap0' ;");
    if (nws_read(rd, buf, sizeof buf, "getSSID") && (p = strstr(buf, "getSSID")) && nws_value(p, "ssid=", wifi[0], 64)) ok++;
    order_fd(fd, "CALL AABTNWS:2 NWS_IEEE80211_getKeylist interface='uap0' ;");
    if (nws_read(rd, buf, sizeof buf, "getKeylist") && (p = strstr(buf, "getKeylist")) && nws_value(p, "keylist=", wifi[1], 64)) ok++;
    if (rd != fd) close(rd);
    close(fd); memset(buf, 0, sizeof buf);
#ifdef __QNXNTO__
    {   FILE *f = popen("PATH=/sbin:/usr/sbin:/bin:/usr/bin:$PATH ifconfig uap0", "r"); char l[200];
        while (f && fgets(l, sizeof l, f)) if ((p = strstr(l, "address: ")) && strlen(p + 9) >= 17) { int i; for (i = 0; i < 17; i++) wifi[2][i] = toupper((unsigned char)p[9 + i]); wifi[2][17] = 0; ok++; }
        if (f) pclose(f); }
#else
    strcpy(wifi[2], "00:11:22:33:44:55"); ok++;
#endif
    return ok == 3;
}

int main(int c, char **v)
{
    static char buf[16384]; int n = 0, r, i, k, bad, own, forever; char ch;
    if (c < 2) { fprintf(stderr, "usage: aa-bt PID [seconds|0=until stopped|undo] [own|device]   (own = Wi-Fi details from the MMI)\n"); return 2; }
    setvbuf(stdout, 0, _IONBF, 0); t0 = time(0);
    {   struct tm *k = gmtime(&t0); char s[60]; if (k) { sprintf(s, "MMI clock %02d:%02d:%02d at 0 s of this log", k->tm_hour, k->tm_min, k->tm_sec); say(s, ""); } }
    if (find(v[1])) return 1;
    if (c > 2 && !strcmp(v[2], "undo")) return undo();
    own = c > 3 && !strcmp(v[3], "own");
    early = c > 3 && !strcmp(v[3], "early");
    if (!early) { struct stat st; if (!stat(wasoff_path(), &st)) { was_off = 1; clean_at = time(0) + 30;
        say("TEST8: BTHS was off at this start (the early run switched it on): the car's history is checked while running", ""); } }
    if (own) { if (!own_wifi("/dev/scp_nws", 0)) { say("the MMI did not give its Wi-Fi details: nothing changed", ""); return 1; } say("Wi-Fi details taken from the MMI itself", ""); }
    else if (c > 2 && !strcmp(v[2], "nwstest")) { int r = own_wifi(v[3], v[4]); unsigned h = 0; for (i = 0; wifi[1][i]; i++) h = h * 31 + (unsigned char)wifi[1][i];
        printf("nwstest %s ssid %s key length %d hash %08x ap %s\n", r ? "ok" : "FAILED", wifi[0], (int)strlen(wifi[1]), h, wifi[2]); return !r; }
    else if (early) say("EARLY run: only switching BTHS on if it is off (nothing offered, nothing changed in memory)", "");
    else for (k = 0; k < 3; k++) { for (i = 0; read(0, &ch, 1) == 1 && ch != '\n'; ) if (ch != '\r' && i < 70) wifi[k][i++] = ch; wifi[k][i] = 0; }
    if (!early && (!wifi[0][0] || !wifi[1][0] || strlen(wifi[2]) != 17)) { say("the Wi-Fi's details did not arrive: nothing changed", ""); return 1; }
#ifdef __QNXNTO__
    {   struct sigaction s, w; memset(&s, 0, sizeof s); s.sa_handler = on_sig; memset(&w, 0, sizeof w); w.sa_handler = on_wake;
        sigaction(SIGALRM, &w, 0); sigaction(SIGTERM, &s, 0); sigaction(SIGINT, &s, 0); sigaction(SIGHUP, &s, 0); signal(SIGPIPE, SIG_IGN); }
    if ((dev_r = dev_w = open(c > 3 && !own && !early ? v[3] : "/dev/scp_pss", O_RDWR)) < 0) { say("no Bluetooth device: ", strerror(errno)); return 1; }
#else
    dev_r = 0; dev_w = 2; (void)on_sig; (void)on_wake;
#endif
    forever = c > 2 && !strcmp(v[2], "0");          /* 0 = until stopped (the car's own start) */
    t_end = forever ? (time_t)0x7fffffff : t0 + (c > 2 ? atoi(v[2]) : 120);
    if (!early) { if ((k = put()) < 0) { say("the trial can't start", ""); if (k == -2) undo(); return 1; }
    say("service number changed in memory", ""); }
    order("CTRL REGS " ME " GCF_Version='1.0' INFO='Android Auto' VERSION='1.0' CONFIG={ };"); order("CTRL REGA " ME " ADDR=" ME " ;"); order("CTRL REGF " ME " ;");
    if (!early) call("BSS_GAP_RegisterEvents event_list={ 'BSS_GAP_SERVICE_REQUEST', 'BSS_GAP_SERVICE_REQUEST_COMPLETE', 'BSS_GAP_SERVICE_REQUEST_ERROR' }");
    if (term_on() || bths_off()) say("LAB: changing services first:", term_on() && bths_off() ? " SPPCRD_TERM on, BTHS off" : term_on() ? " SPPCRD_TERM on" : " BTHS off");
    lab_step = 1; pre_deadline = time(0) + 10;
    call("BSS_GAP_SupportedServicesGet");          /* first the car's list (and a change if needed), only then Android Auto is offered */
    {   pthread_t th; if (pthread_create(&th, 0, hk_thread, 0)) say("no housekeeping thread: a broken session needs the phone's Wi-Fi off/on", ""); else pthread_detach(th); }
    while (!stop && time(0) < t_end) {
        if (!forever) alarm((unsigned)(t_end - time(0)) + 1);          /* the trial's time limit only */
        r = read(dev_r, buf + n, sizeof buf - 1 - n);
        if (r <= 0) { if (r < 0 && errno == EINTR) continue; { char t[60]; sprintf(t, " (read %d, errno %d)", r, r < 0 ? errno : 0); say("the Bluetooth device ended", t); } break; }
        for (i = 0; i < r; i++) if (!buf[n + i]) buf[n + i] = ' ';         /* the device ends messages with a zero byte */
        n += r; buf[n] = 0;
        for (;;) {                                               /* a message ends with ; outside quotes */
            int q = 0; for (i = 0; i < n && (q || buf[i] != ';'); i++) if (buf[i] == '\'') q = !q;
            if (i == n) break;
            buf[i] = 0; for (k = 0; k < i && isspace((unsigned char)buf[k]); k++) ;
            message(buf + k); n -= i + 1; memmove(buf, buf + i + 1, n + 1);
        }
        if (n > (int)sizeof buf - 200) n = 0;
    }
    alarm(0); stop = 0;
    if (bths > 0) { char s[60]; sprintf(s, "BSS_BTHS_Close handle=%d", bths); call(s); }
    if (handle > 0) { char s[60]; sprintf(s, "BSS_SPPCRD_Close handle=%d", handle); call(s); sleep(1); say("service closed", ""); }
    bad = early ? 0 : undo();
    if (early && enable_tries && svc_state == 0) say("RESULT: EARLY: BTHS not switched on in time (the normal run tries again)", "");
    if (dev_r > 2) close(dev_r);
    memset(wifi, 0, sizeof wifi); return bad;
}
