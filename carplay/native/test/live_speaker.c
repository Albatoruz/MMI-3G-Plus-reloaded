/* Host-only io-media reader. No devices, threads or QNX APIs are mocked
 * inside the PCM producer or the live SBC buffer. */
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static volatile sig_atomic_t stopping;
static void stop_requested(int sig) { (void)sig; stopping = 1; }
static void milestone(const char *event) { fprintf(stderr,"%s\n", event); }
static uint64_t aa_mono_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000 + t.tv_nsec/1000;
}
#define CP_SBC_TEST
#include "../cp_speaker.h"
static int opens, plays, stops, reject;
static pthread_t consumer;
static int sbc_attach(const char *p) { assert(strstr(p,"/live.sbc")); return reject ? -1 : 0; }
int iom_open(const char *name) { assert(!opens++); return dup(2); }
int iom_output(int fd,const char *url) { assert(!strcmp(url,reject ? "mixer:DSPOUT_TDM1_20_SAD" : "mixer:DSPOUT_TDM1_20_SAD?delay=130")); return 0; }
int iom_input(int fd,const char *p,long long id) { assert(reject ? strstr(p,"/carplay.wav") != NULL : (!strncmp(p,"sbc:/",5) && strstr(p,"/live.sbc"))); return 0; }
static void *read_stream(void *ignored)
{
    unsigned char b[4096], again[4096];
    unsigned offset = 0;
    assert(stream_read(&stream,SBC_TOTAL-32,b,64)==-2 && stream.consumed==0);
    assert(stream_read(&stream,SBC_TOTAL,b,64)==0);
    while (offset < (4*44100/128)*SBC_BYTES) {
        pthread_mutex_lock(&stream_lock);
        int n = stream_read(&stream,offset,b,512);
        if (n > 0) {
            assert(stream_read(&stream,offset,again,n)==n && !memcmp(b,again,n));
            stream_progress = aa_mono_us();
        }
        pthread_mutex_unlock(&stream_lock);
        if (n > 0) {
            assert(fwrite(b,1,n,stdout)==(size_t)n);
            offset += n;
        }
        usleep(n > 0 ? n*1000000ULL/SBC_SECOND : 1000);
    }
    fflush(stdout);
    return NULL;
}
int iom_play(int fd) { assert(!plays++); return reject ? 0 : pthread_create(&consumer,NULL,read_stream,NULL); }
int iom_stop(int fd) { assert(!stops++); return reject ? 0 : pthread_join(consumer,NULL); }
int iom_input_off(int fd) { return 0; }
int main(void)
{
    reject = getenv("REJECT_STREAM") != NULL;
    int r = cp_speaker();
    assert(opens==1 && plays==1 && stops==1);
    return r;
}
