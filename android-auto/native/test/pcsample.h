/* Poor man's profiler for the MMI: a 1 ms timer signal notes the program counter. PCS_START(); ... pcs_dump("file"); */
#include <signal.h>
#include <time.h>
#include <ucontext.h>
static unsigned pcs[60000]; static volatile int pcsn;
static void pcs_h(int s, siginfo_t *i, void *c) { if (pcsn < 60000) pcs[pcsn++] = ((ucontext_t *)c)->uc_mcontext.cpu.pc; (void)s; (void)i; }
static void pcs_start(void)
{
    struct sigaction a; struct sigevent e; struct itimerspec t; timer_t id;
    memset(&a, 0, sizeof a); a.sa_sigaction = pcs_h; a.sa_flags = SA_SIGINFO; sigaction(SIGUSR2, &a, 0);
    SIGEV_SIGNAL_INIT(&e, SIGUSR2); timer_create(CLOCK_REALTIME, &e, &id);
    t.it_value.tv_sec = 0; t.it_value.tv_nsec = 1000000; t.it_interval = t.it_value; timer_settime(id, 0, &t, 0);
}
static void pcs_dump(const char *n) { FILE *f = fopen(n, "wb"); int k = pcsn; if (f) { fwrite(pcs, 4, k, f); fclose(f); } printf("%d samples\n", k); }
