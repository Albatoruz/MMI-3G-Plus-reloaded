/* MMI: can a program with threads start another one and talk to it (proc.c)? Uses /bin/cat only, changes nothing. */
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "../aa.h"
#include "../proc.h"
void aa_log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
static void *th(void *a) { for (;;) sleep(1); return a; }
int main(void)
{
    const char *v[] = { "/bin/cat", 0 }, *none[] = { "/nowhere", 0 }; pthread_t t; proc_t *p; char b[64]; int i, n, ok = 0;
    pthread_create(&t, 0, th, 0); pthread_create(&t, 0, th, 0);
    printf("missing program refused: %s\n", proc_start_args(none) ? "NO" : "ok");
    for (i = 0; i < 20; i++) {
        if (!(p = proc_start_args(v))) { printf("start FAILED\n"); return 1; }
        n = proc_write(p, "hello\n", 6) ? -1 : proc_read(p, b, sizeof b); ok += n == 6 && !memcmp(b, "hello\n", 6);
        proc_eof(p); n = proc_read(p, b, sizeof b); ok += n < 0; proc_stop(p, 0);
    }
    printf("20 rounds: %d of 40 ok\nRESULT %s\n", ok, ok == 40 ? "ok" : "FAILED"); return ok != 40;
}
