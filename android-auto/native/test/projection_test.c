/* USB-free pipe test. Pass the path to the standalone test source. */
#include <assert.h>
#include "../projection.h"
#include "../avilive.h"
static void fail(const char *msg, ...) { abort(); }

static int next(struct projection *p, size_t *n)
{
    int i, tag;
    for (i = 0; i < 2000; i++) {
        tag = projection_read(p,n);
        if (tag) return tag;
        usleep(1000);
    }
    return -2;
}

int main(int argc, char **argv)
{
    const char *args[] = {argv[1], NULL};
    struct projection p;
    size_t n;
    int fd[2];
    unsigned char buf[64];
    assert(argc == 2);
    assert(!projection_start(&p,args));
    assert(next(&p,&n)=='V' && n==37);
    {
        avilive_t *film = avilive_new(800,480,30,4,fail);
        assert(film);
        avilive_push(film,p.buf+4,(int)n);
        assert(avilive_ready(film));
        avilive_free(film);
    }
    assert(!projection_send(&p,"left\n",5));
    assert(next(&p,&n)=='A' && n==2 && p.buf[4]==6 && !p.buf[5]);
    assert(next(&p,&n)=='M' && !n);
    assert(next(&p,&n)=='m' && !n);
    assert(next(&p,&n)=='H' && !n);
    assert(next(&p,&n)=='E' && !n);
    assert(next(&p,&n)==-1);
    projection_stop(&p);
    assert(!pipe(fd));
    p.buf=buf; p.output=fd[0]; p.have=0; p.need=4;
    assert(!fcntl(fd[0],F_SETFL,O_NONBLOCK));
    assert(write(fd[1],"V\0",2)==2 && projection_read(&p,&n)==0);
    assert(write(fd[1],"\0\2x",3)==3 && projection_read(&p,&n)==0);
    assert(write(fd[1],"y",1)==1 && projection_read(&p,&n)=='V' && n==2);
    assert(write(fd[1],"V\020\0\1",4)==4 && projection_read(&p,&n)==-1);
    close(fd[0]); close(fd[1]);
    return 0;
}
