#ifndef AA_PROC_H
#define AA_PROC_H
#include <stddef.h>
typedef struct proc proc_t;
/* start "cmd"; write_to: we feed its stdin; read_from: we read its stdout. NULL on failure */
proc_t *proc_start(const char *cmd, int write_to, int read_from);
int proc_write(proc_t *p, const void *d, size_t n);    /* 0 ok */
int proc_read(proc_t *p, void *d, size_t n);           /* blocking; bytes or -1 */
void proc_stop(proc_t *p, int kill);                   /* close pipes; kill = terminate now */
proc_t *proc_start_args(const char *const *argv);      /* program with arguments, both pipes. Also from a process with threads */
void proc_eof(proc_t *p);                              /* close its stdin only */
void proc_leave(proc_t *p);                            /* it hangs: ask it to end, do not wait */
#endif
