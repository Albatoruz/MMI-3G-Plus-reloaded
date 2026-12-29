/* Follow Android Auto's livefile_qnx.c resource manager pattern. Only
 * attach a new file under our private session directory. The kernel
 * removes it when this speaker child exits. */
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
static dispatch_t *wave_dispatch;
static int wave_io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *o)
{
    static unsigned char block[4096];
    iofunc_ocb_t *ocb = (iofunc_ocb_t *)o;
    int r = iofunc_read_verify(ctp,msg,ocb,NULL);
    int xt = msg->i.xtype & _IO_XTYPE_MASK;
    long long off = ocb->offset;
    unsigned n = msg->i.nbytes;
    uint64_t deadline = aa_mono_us() + 100000;
    if (r != EOK) return r;
    if (xt == _IO_XTYPE_OFFSET) off = ((struct _xtype_offset *)(&msg->i+1))->offset;
    else if (xt != _IO_XTYPE_NONE) return ENOSYS;
    if (off < 0) return EINVAL;
    if (n > sizeof block) n = sizeof block;
    for (;;) {
        unsigned before;
        pthread_mutex_lock(&stream_lock);
        before = stream.consumed;
        r = off >= WAV_BYTES ? 0 : wave_read(&stream,(unsigned)off,block,n);
        if (r < 0 && (wave_done || stopping)) r = 0;
        if (r < 0 && aa_mono_us() >= deadline) {
            /* Pace a dry input with 20 ms of silence. Keep byte alignment. */
            static const unsigned char silence[640];
            wave_add(&stream,silence,sizeof silence);
            r = wave_read(&stream,(unsigned)off,block,n);
        }
        if (stream.consumed != before) wave_progress = aa_mono_us();
        pthread_mutex_unlock(&stream_lock);
        if (r >= 0) break;
        usleep(3000);
    }
    if (MsgReply(ctp->rcvid,r,block,r) == 0 && xt == _IO_XTYPE_NONE)
        ocb->offset = off+r;
    return _RESMGR_NOREPLY;
}

static void *wave_server(void *unused)
{
    dispatch_context_t *c = dispatch_context_alloc(wave_dispatch);
    (void)unused;
    while (c) {
        dispatch_context_t *next = dispatch_block(c);
        if (next) { c = next; dispatch_handler(c); }
        else if (errno != EINTR) break;
    }
    return NULL;
}

static int wave_attach(const char *path)
{
    static iofunc_attr_t attr;
    static resmgr_connect_funcs_t cf;
    static resmgr_io_funcs_t io;
    resmgr_attr_t ra;
    pthread_t thread;
    wave_dispatch = dispatch_create();
    if (!wave_dispatch) return -1;
    memset(&ra,0,sizeof ra);
    ra.nparts_max = 1;
    ra.msg_max_size = 4096;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS,&cf,_RESMGR_IO_NFUNCS,&io);
    io.read = wave_io_read;
    iofunc_attr_init(&attr,S_IFREG | 0400,NULL,NULL);
    attr.nbytes = WAV_BYTES;
    int id = resmgr_attach(wave_dispatch,&ra,path,_FTYPE_ANY,_RESMGR_FLAG_BEFORE,&cf,&io,&attr);
    if (id < 0) return -1;
    if (pthread_create(&thread,NULL,wave_server,NULL)) {
        resmgr_detach(wave_dispatch,id,_RESMGR_DETACH_ALL);
        return -1;
    }
    pthread_detach(thread);
    return 0;
}
