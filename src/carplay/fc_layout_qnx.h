/* SPDX-License-Identifier: GPL-3.0-only
 * Included only by the explicitly enabled F32 test build of cp_audio.c. */
#include <atomic.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/stat.h>
#include "fc_layout.h"

#ifdef CP103_OFFLINE
#define FC_SHM "/nbt-cp-fc141-replay"
#else
#define FC_SHM "/nbt-cp-fc141"
#endif
#define FC_REGISTER "/dev/sysregs/AUDIO_CHANNEL_0"
static struct fc_live *fc_output;
static unsigned fc_format, fc_mask;
static int fc_was_stereo;
static volatile sig_atomic_t fc_abort;
static uint32_t fc_owner;
static int fc_knob_pid;
static int car_source(void);
static uint32_t fc_now(void) { return (uint32_t)ms_now(); }
static void fc_wait(unsigned ms) { sleep_ms(ms); }
static void fc_signal(int sig) { (void)sig; fc_abort=1; }
static int fc_cancelled(void) { return fc_abort != 0; }
static void fc_note(const char *fmt, ...)
{
    va_list ap;
    va_start(ap,fmt);
    printf("[FC141 %u] ",fc_now());
    vprintf(fmt,ap);
    putchar('\n');
    fflush(stdout);
    va_end(ap);
}
static int fc_read(void)
{
    static int reported;
    uint16_t v=0;
    int fd=open(FC_REGISTER,O_RDONLY|O_NONBLOCK);
    int n=fd<0 ? -1 : read(fd,&v,sizeof v);
    int err=errno;
    if (fd>=0) close(fd);
    if (n!=2 && !reported) {
        fc_note("Register %s failed: bytes=%d errno=%d",fd<0 ? "open" : "read",n,n<0 ? err : 0);
        reported=1;
    }
    return n==2 ? (int)v : -1;
}
static int fc_write(uint16_t v)
{
    int fd=open(FC_REGISTER,O_RDWR|O_NONBLOCK);
    if (fd<0) { fc_note("open failed errno=%d",errno); return -1; }
    int n=write(fd,&v,sizeof v);
    int err=errno;
    close(fd);
    if (n<0) fc_note("write failed errno=%d",err);
    return n;
}
static int fc_route(void)
{
    char pid[20];
    int n=file_read("/fs/ram3/nbt-aa-fc-playing",pid,sizeof(pid)-1);
    if (n<=0) return 0;
    pid[n]=0;
    int knob=atoi(pid);
    if (!fc_knob_pid) fc_knob_pid=knob;
    return knob>1 && knob==fc_knob_pid && kill(knob,0)==0 && fc_owner>1 && kill((pid_t)fc_owner,0)==0 &&
           car_source()==0xfc && access(OUT_OPEN_FLAG,F_OK)==0 &&
           access("/fs/ram3/nbt-aa-phonecall",F_OK)!=0 &&
           access("/fs/ram3/nbt-aa-call",F_OK)!=0 &&
           access("/fs/ram3/nbt-cp-siri-mic-want",F_OK)!=0 &&
           access("/fs/ram3/nbt-cp-tel-want",F_OK)!=0;
}
static struct fc_live *fc_map(int create)
{
    struct stat st;
    struct fc_live *p;
    if (create) shm_unlink(FC_SHM);
    int fd=shm_open(FC_SHM,O_RDWR|(create ? O_CREAT|O_EXCL : 0),0600);
    if (fd<0) return NULL;
    if ((create && ftruncate(fd,sizeof *p)) || fstat(fd,&st) || st.st_size!=(off_t)sizeof *p) {
        close(fd); return NULL;
    }
    p=mmap(NULL,sizeof *p,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    if (p==MAP_FAILED) return NULL;
    if (create) { memset(p,0,sizeof *p); p->pid=(uint32_t)getpid(); }
    return p;
}

/* Invoked only by the dedicated second process started from the laptop. */
int fc_layout_trial(int refresh)
{
    struct fc_live *p=fc_map(0);
    if (!p) { fc_note("STOP no 0141 player on 00FC. Check build, source and CarPlay."); return 2; }
    if (atomic_set_value((volatile unsigned *)&p->busy,1)) {
        munmap(p,sizeof *p);
        fc_note("STOP another trial owns this session"); return 2;
    }
    signal(SIGINT,fc_signal); signal(SIGTERM,fc_signal); signal(SIGHUP,fc_signal);
    signal(SIGPIPE,fc_signal);
    fc_owner=p->pid;
    if (!fc_route()) {
        fc_note("STOP need unmuted 00FC alone, no calls, active media output (source=%04x knob=%d out=%d)",
                car_source(),fc_knob_pid,access(OUT_OPEN_FLAG,F_OK)==0);
        atomic_clr((volatile unsigned *)&p->busy,1);
        munmap(p,sizeof *p);
        return 2;
    }
    int rc=fc_experiment(p,refresh);
    atomic_clr((volatile unsigned *)&p->busy,1);
    munmap(p,sizeof *p);
    fc_note("END result=%d",rc);
    return rc;
}

/* The player never opens the register. Publish only successful A2I deliveries.
 * The mapping is per CarPlay process. A closed output ends the current trial. */
static void fc_lost_output(void)
{
    if (!fc_output) return;
    fc_output->format=0;
    fc_output->stereo_until=0;
    fc_output->generation++;
    fc_was_stereo=0;
}
static void fc_prepare(const int16_t *pcm, unsigned frames)
{
    fc_mask=0;
    if (!fc_output || !fc_output->busy || !fc_apac(fc_format)) return;
    unsigned i,c;
    for (i=0;i<frames && fc_mask!=63;i++)
        for (c=0;c<6;c++) {
            int v=pcm[i*8+2+c];
            if (v>32 || v< -32) fc_mask |= 1u<<c;
        }
}
static void fc_delivered(uint32_t flags, uint32_t now)
{
    struct fc_live *p=fc_output;
    if (!p) return;
    if (flags==MULTI_STEREO) {
        p->stereo_writes++;
        fc_was_stereo=1;
    } else if (fc_was_stereo) {
        p->return_writes++;
        fc_was_stereo=0;
    }
    if (fc_format) {
        unsigned c;
        p->format=fc_format;
        for (c=0;c<6;c++) if (fc_mask & (1u<<c)) p->active[c]++;
        p->blocks++;
        p->rendered_ms=now;
    }
}
