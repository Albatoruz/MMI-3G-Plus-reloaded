/* One-shot factory Bluetooth handover check. Run in a private RAM directory.
 * Only the supervisor writes the final outcome. No HCI traffic or chip reset. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#ifdef __QNXNTO__
#include <share.h>
#define PAUSE 400000
#define LIMIT 12
static int connect_gcf(void) { return open("/dev/scp_pss", O_RDWR); }
static int check_uart(void) {
    return sopen("/dev/serfpga1", O_RDONLY|O_NONBLOCK|O_NOCTTY, SH_DENYRW);
}
#elif defined(TEST_HANDOVER)
#include <sys/socket.h>
#include <sys/un.h>
#define PAUSE 10000
#define LIMIT 1
static int connect_gcf(void) {
    struct sockaddr_un a = {0};
    int fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    a.sun_family = AF_UNIX;
    strcpy(a.sun_path, "router");
    return connect(fd,(struct sockaddr *)&a,sizeof a) ? -1 : fd;
}
static int check_uart(void) { puts("UART attempt"); return open("uart",O_RDONLY); }
#else
#error Use QNX or the isolated test harness
#endif

static char name[16], buf[16384];
static unsigned seq;
static int send_msg(int fd, const char *msg) {
    size_t n = strlen(msg);
    return write(fd,msg,n) == (ssize_t)n;
}
static int registration(int fd,int attempt) {
    char msg[160];
    sprintf(name,"MMIBT%d",attempt);
    sprintf(msg,"CTRL REGS %s GCF_Version='1.0' INFO='MMI test' VERSION='1.0' CONFIG={ };",name);
    if (!send_msg(fd,msg)) return 0;
    sprintf(msg,"CTRL REGA %s ADDR=%s ;",name,name);
    if (!send_msg(fd,msg)) return 0;
    sprintf(msg,"CTRL REGF %s ;",name);
    return send_msg(fd,msg);
}
static char *call(int fd,const char *op) {
    char msg[144], tag[96];
    size_t used=0;
    sprintf(tag,"%s:%u BSS_GAP_%s ",name,++seq,op);
    sprintf(msg,"CALL %s;",tag);
    if (!send_msg(fd,msg)) return NULL;
    while (used < sizeof buf-1) {
        ssize_t n=read(fd,buf+used,sizeof buf-1-used);
        if (n<=0) return NULL;
        for (int i=0;i<n;++i) if (!buf[used+i]) buf[used+i]=' ';
        used+=n;
        buf[used]=0;
        char *start=buf, *end;
        while ((end=strchr(start,';'))) {
            *end=0;
            start+=strspn(start," \t\r\n");
            if (!strncmp(start,"RESP ",5) && strstr(start+5,tag)) {
                if (strstr(start,"BSS_GAP_ERROR_NONE")) return start;
                printf("%s refused or missing success code\n",op);
                return NULL;
            }
            start=end+1;
        }
        used-=start-buf;
        memmove(buf,start,used);
    }
    return NULL;
}
enum state { UNKNOWN, ON, OFF, DISABLED };
static enum state status(int fd) {
    char *r=call(fd,"StatusGet");
    if (r && strstr(r,"BSS_GAP_STATUS_ON")) return ON;
    if (r && strstr(r,"BSS_GAP_STATUS_OFF")) return OFF;
    if (r && strstr(r,"BSS_GAP_STATUS_DISABLED")) return DISABLED;
    return UNKNOWN;
}
static int probe(int fd) {
    enum state s=status(fd);
    if (s!=ON) {
        puts(s==OFF?"Skipped: already OFF":s==DISABLED?"Skipped: disabled":"Skipped: unknown state");
        return 2;
    }
    puts("Initial status ON");
    char *r=call(fd,"RadioStatusGet");
    char *p=r?strstr(r,"address_list="):NULL;
    if (!p) { puts("Skipped: missing link state"); return 2; }
    p+=strlen("address_list=");
    p+=strspn(p," \t\r\n");
    if (*p++!='{' || p[strspn(p," \t\r\n")]!='}') {
        puts("Skipped: connected device or unclear link state");
        return 2;
    }
    int marker=open("restore.pending",O_CREAT|O_EXCL|O_WRONLY,0600);
    if (marker<0) return 2;
    close(marker);
    puts("No active links. Requesting Close");
    if (!call(fd,"Close")) return 2;
    for (int i=0;i<10;++i) {
        usleep(PAUSE);
        s=status(fd);
        if (s==OFF) {
            puts("Status OFF confirmed");
            int uart=check_uart();
            if (uart<0) { printf("UART open failed errno=%d\n",errno); return 2; }
            if (close(uart)) return 2;
            puts("UART deny-share open and close succeeded");
            return 0;
        }
        if (s!=ON) break;
    }
    puts("OFF unconfirmed. Skipping UART");
    return 2;
}
static int restore(int fd,int attempt) {
    /* First try to reopen even when StatusGet is unavailable during shutdown. */
    if (attempt>1 && status(fd)==ON) return 0;
    puts("Requesting Open");
    if (call(fd,"Open")) puts("Open acknowledged");
    for (int i=0;i<10;++i) {
        usleep(PAUSE);
        if (status(fd)==ON) {
            usleep(PAUSE);
            if (status(fd)==ON) return 0;
        }
    }
    return 2;
}
static int worker(int attempt) {
    pid_t pid=fork();
    if (pid<0) return 2;
    if (!pid) {
        signal(SIGALRM,SIG_DFL);
        alarm(LIMIT);
        int fd=connect_gcf();
        if (fd<0 || !registration(fd,attempt)) { puts("Router unavailable"); _exit(2); }
        int result=attempt?restore(fd,attempt):probe(fd);
        close(fd);
        _exit(result);
    }
    int w;
    while (waitpid(pid,&w,0)<0) if (errno!=EINTR) return 2;
    if (!WIFEXITED(w)) { puts("Worker timed out or interrupted"); return 2; }
    return WEXITSTATUS(w);
}
int main(void) {
    setvbuf(stdout,NULL,_IONBF,0);
    signal(SIGPIPE,SIG_IGN);
    signal(SIGHUP,SIG_IGN);
    signal(SIGINT,SIG_IGN);
    signal(SIGTERM,SIG_IGN);
    if (access("restore.pending",F_OK)==0) return 3;
    int result=worker(0);
    if (access("restore.pending",F_OK)) { puts("No Close requested"); return 2; }
    for (int i=1;i<=3;++i) {
        usleep(PAUSE);
        if (!worker(i)) {
            puts("Factory Bluetooth ON confirmed");
            unlink("restore.pending");
            return result;
        }
    }
    puts("RESTORE UNCONFIRMED. Check Bluetooth and restart MMI if needed.");
    return 3;
}
