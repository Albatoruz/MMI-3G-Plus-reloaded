/* PC stand-in for aa-chip (viewtest.py). Behaviour from the file "mode": ok, unusable, crash (while shown), hang (while shown),
 * nohide (does not answer hide), dieprep (ends while preparing), hangonce (hangs while shown the first time only),
 * slowend (needs 2.5 s to put Audi's values back at the end, like the car when busy). */
#include <stdio.h>
#include <string.h>
#include <windows.h>
static void note(const char *s) { FILE *o = fopen("layers.txt", "a"); if (o) { fprintf(o, "chip %s\n", s); fclose(o); } }
static void out(const char *s) { printf("%s\n", s); fflush(stdout); }
int main(int c, char **v)
{
    char m[32] = "ok", b[256]; FILE *f = fopen("mode", "r"); int n = 0, want = 0, ready = 0, shown = 0; DWORD k, t0, beat, at = 0; HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    if (f) { fscanf(f, "%31s", m); fclose(f); }
    note(v[1]);
    if (!strcmp(v[1], "off")) return 0;
    if (!strcmp(m, "unusable")) { out("@unusable"); return 1; }
    Sleep(800); if (!strcmp(m, "dieprep")) { out("@end"); return 1; }
    out("@ready"); beat = t0 = GetTickCount();
    for (;;) {
        while (PeekNamedPipe(h, 0, 0, 0, &k, 0) && k) {
            char *e; if (!ReadFile(h, b + n, sizeof b - 1 - n, &k, 0)) break; n += k; b[n] = 0; beat = GetTickCount();
            while ((e = strchr(b, '\n'))) {
                *e = 0; if (strcmp(b, "t")) note(b);
                if (!strcmp(b, "play")) { ready = 1; t0 = GetTickCount(); }
                if (!strcmp(b, "show")) want = 1;
                if (!strcmp(b, "t")) out("@t");
                if (!strcmp(b, "hide") && strcmp(m, "nohide")) { want = 0; if (shown) note("layer 16"); shown = 0; out("@hidden"); }
                n -= e + 1 - b; memmove(b, e + 1, n + 1);
            }
        }
        if (!PeekNamedPipe(h, 0, 0, 0, &k, 0)) break;
        if (want && ready && !shown && GetTickCount() - t0 > 300) { shown = 1; at = GetTickCount(); note("layer 37"); out("@shown"); }
        if (shown && GetTickCount() - at > 700 && !strcmp(m, "crash")) { note("crash"); return 7; }
        if (shown && GetTickCount() - at > 700 && !strcmp(m, "hang")) { note("hang"); Sleep(60000); }
        if (shown && GetTickCount() - at > 700 && !strcmp(m, "hangonce")) { FILE *o = fopen("hung", "r"); if (!o) { o = fopen("hung", "w"); if (o) fclose(o); note("hang"); Sleep(60000); } else fclose(o); }
        Sleep(10);
    }
    if (shown) note("layer 16");
    Sleep(strcmp(m, "slowend") ? 400 : 2500); note("end"); out("@end"); return 0;
}
