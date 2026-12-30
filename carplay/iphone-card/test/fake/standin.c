/* Under QNX's ksh.exe a stand-in must be a real program: NAME runs "bash $STANDIN/NAME.sh ..." (cp-show: iphone-show.sh). */
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
int main(int c, char **v)
{
    char me[1024], script[2048], line[8192]; char *n; int i; STARTUPINFOA si = {sizeof si}; PROCESS_INFORMATION pi; DWORD rc = 1; HANDLE job; JOBOBJECT_EXTENDED_LIMIT_INFORMATION ji;
    GetModuleFileNameA(0, me, sizeof me); n = strrchr(me, '\\') + 1; if (strstr(n, ".exe")) *strstr(n, ".exe") = 0;
    if (!strcmp(n, "cp-show")) n = "iphone-show";
    snprintf(script, sizeof script, "%s/%s.sh", getenv("STANDIN"), n);
    snprintf(line, sizeof line, "bash \"%s\"", script);
    for (i = 1; i < c; i++) snprintf(line + strlen(line), sizeof line - strlen(line), " \"%s\"", v[i]);
    job = CreateJobObjectA(0, 0); memset(&ji, 0, sizeof ji); ji.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;     /* killed with us */
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &ji, sizeof ji);
    if (!CreateProcessA("C:\\Program Files\\Git\\usr\\bin\\bash.exe", line, 0, 0, 1, CREATE_SUSPENDED, 0, 0, &si, &pi)) return 127;
    AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); WaitForSingleObject(pi.hProcess, INFINITE); GetExitCodeProcess(pi.hProcess, &rc);
    return (int)rc;
}
