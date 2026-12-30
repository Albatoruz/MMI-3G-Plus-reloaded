/* Host-only io-media stand-in. Exercise the same player loop as QNX. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "iomplay.h"

static int stage;
int iom_open(const char *name)
{
    assert(!stage && !strcmp(name,"mmi_carplay"));
    stage = 1;
    return dup(2);
}
int iom_output(int fd, const char *url)
{
    assert(fd >= 0 && stage == 1 && !strcmp(url,"mixer:DSPOUT_TDM1_20_SAD"));
    stage = 2;
    return getenv("FAIL_OUTPUT") ? -1 : 0;
}
int iom_input(int fd, const char *path, long long id)
{
    static int clip;
    char name[32];
    assert(stage == 2 && path[0] == '/' && id == 1);
    snprintf(name,sizeof name,"clip%d.wav",++clip);
    assert(!link(path,name));
    stage = 3;
    return 0;
}
int iom_play(int fd) { assert(stage == 3); stage = 4; return 0; }
int iom_stop(int fd) { assert(stage == 4); stage = 5; return 0; }
int iom_input_off(int fd) { assert(stage == 5); stage = 0; return 0; }
