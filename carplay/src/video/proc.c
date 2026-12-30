/* Helper processes for aa-hu's streams: a command we write to (video, speech, system sounds) or read
 * from (microphone). Windows: CreateProcess with pipes. QNX/POSIX: pipe + fork + /bin/sh -c.
 * The microphone helper is killed when the phone closes the microphone. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aa.h"
#include "proc.h"
#ifdef _WIN32
#include <windows.h>
struct proc { HANDLE hp, in_w, out_r; };
static DWORD pipe_size = 1 << 20;

proc_t *proc_start(const char *cmd, int write_to, int read_from)
{
    SECURITY_ATTRIBUTES sa; STARTUPINFOA si; PROCESS_INFORMATION pi;
    HANDLE in_r = 0, in_w = 0, out_r = 0, out_w = 0;
    proc_t *p;
    char *line;
    memset(&sa, 0, sizeof sa); sa.nLength = sizeof sa; sa.bInheritHandle = TRUE;
    if (write_to && !CreatePipe(&in_r, &in_w, &sa, pipe_size)) return 0;
    if (read_from && !CreatePipe(&out_r, &out_w, &sa, 1 << 16)) return 0;
    if (in_w) SetHandleInformation(in_w, HANDLE_FLAG_INHERIT, 0);
    if (out_r) SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0);
    memset(&si, 0, sizeof si); si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in_r ? in_r : GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = out_w ? out_w : GetStdHandle(STD_ERROR_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    line = _strdup(cmd);
    if (!CreateProcessA(0, line, 0, 0, TRUE, CREATE_NO_WINDOW, 0, 0, &si, &pi)) {
        aa_log("helper failed to start (%lu): %s", (unsigned long)GetLastError(), cmd);
        free(line); return 0;
    }
    free(line);
    CloseHandle(pi.hThread);
    if (in_r) CloseHandle(in_r);
    if (out_w) CloseHandle(out_w);
    p = (proc_t *)calloc(1, sizeof *p);
    p->hp = pi.hProcess; p->in_w = in_w; p->out_r = out_r;
    return p;
}

int proc_write(proc_t *p, const void *d, size_t n)
{
    DWORD w;
    return (p && p->in_w && WriteFile(p->in_w, d, (DWORD)n, &w, 0) && w == n) ? 0 : -1;
}

int proc_read(proc_t *p, void *d, size_t n)
{
    DWORD r;
    if (!p || !p->out_r || !ReadFile(p->out_r, d, (DWORD)n, &r, 0)) return -1;
    return (int)r;
}

void proc_stop(proc_t *p, int kill)
{
    if (!p) return;
    if (p->in_w) CloseHandle(p->in_w);
    if (kill) TerminateProcess(p->hp, 0);
    else if (WaitForSingleObject(p->hp, 3000) != WAIT_OBJECT_0) TerminateProcess(p->hp, 0);
    if (p->out_r) CloseHandle(p->out_r);
    CloseHandle(p->hp);
    free(p);
}
proc_t *proc_start_args(const char *const *v)
{
    char b[2048]; int n = 0;
    for (b[0] = 0; *v; v++) n += snprintf(b + n, sizeof b - (size_t)n, "%s\"%s\"", n ? " " : "", *v);
    pipe_size = 5120;                                   /* as QNX: a program that takes nothing is noticed */
    {   proc_t *p = proc_start(b, 1, 1); pipe_size = 1 << 20; return p; }
}
void proc_eof(proc_t *p) { if (p && p->in_w) { CloseHandle(p->in_w); p->in_w = 0; } }
void proc_leave(proc_t *p) { if (p) TerminateProcess(p->hp, 0); }
#else
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/wait.h>
struct proc { pid_t pid; int in_w, out_r; };

proc_t *proc_start(const char *cmd, int write_to, int read_from)
{
    int pin[2] = {-1, -1}, pout[2] = {-1, -1};
    proc_t *p;
    pid_t pid;
    if (write_to && pipe(pin)) return 0;
    if (read_from && pipe(pout)) return 0;
    pid = fork();
    if (pid < 0) { aa_log("helper fork failed: %s", cmd); return 0; }
    if (pid == 0) {
        if (write_to) { dup2(pin[0], 0); close(pin[0]); close(pin[1]); }
        if (read_from) { dup2(pout[1], 1); close(pout[0]); close(pout[1]); }
        execl("/bin/sh", "sh", "-c", cmd, (char *)0);
        _exit(127);
    }
    if (write_to) close(pin[0]);
    if (read_from) close(pout[1]);
    p = (proc_t *)calloc(1, sizeof *p);
    p->pid = pid; p->in_w = pin[1]; p->out_r = pout[0];
    signal(SIGPIPE, SIG_IGN);
    return p;
}

int proc_write(proc_t *p, const void *d, size_t n)
{
    const unsigned char *b = (const unsigned char *)d;
    while (p && p->in_w >= 0 && n) {
        ssize_t w = write(p->in_w, b, n);
        if (w <= 0) return -1;
        b += w; n -= (size_t)w;
    }
    return p && !n ? 0 : -1;
}

int proc_read(proc_t *p, void *d, size_t n)
{
    ssize_t r;
    if (!p || p->out_r < 0) return -1;
    r = read(p->out_r, d, n);
    return r <= 0 ? -1 : (int)r;
}

void proc_stop(proc_t *p, int kill_it)
{
    int st;
    if (!p) return;
    if (p->in_w >= 0) close(p->in_w);
    if (kill_it) kill(p->pid, SIGTERM);
    waitpid(p->pid, &st, 0);
    if (p->out_r >= 0) close(p->out_r);
    free(p);
}
#ifdef __QNXNTO__
#include <spawn.h>
extern char **environ;
/* QNX 6.3: fork() fails in a process that has threads, spawn() does not */
proc_t *proc_start_args(const char *const *v)
{
    int in[2], out[2], map[3]; struct inheritance h; pid_t pid; proc_t *p;
    if (pipe(in)) return 0;
    if (pipe(out)) { close(in[0]); close(in[1]); return 0; }
    fcntl(in[1], F_SETFD, FD_CLOEXEC); fcntl(out[0], F_SETFD, FD_CLOEXEC);
    memset(&h, 0, sizeof h); map[0] = in[0]; map[1] = map[2] = out[1];
    pid = spawn(v[0], 3, map, &h, (char *const *)v, environ);
    close(in[0]); close(out[1]);
    if (pid < 0 || !(p = (proc_t *)calloc(1, sizeof *p))) { close(in[1]); close(out[0]); return 0; }
    p->pid = pid; p->in_w = in[1]; p->out_r = out[0];
    return p;
}
#endif
void proc_eof(proc_t *p) { if (p && p->in_w >= 0) { close(p->in_w); p->in_w = -1; } }
void proc_leave(proc_t *p) { if (p) kill(p->pid, SIGTERM); }
#endif
