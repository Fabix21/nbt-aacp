/* Session adapter. Owner calls receive with a bounded timeout. No OS sockets. */
#include "cp.h"
#include "cp103.h"
#include "cp_bplist.h"
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <time.h>

struct cp103_session {
    int negotiated, listener, fd;
    pthread_mutex_t lock;
    pthread_t thread;
    int running, stopping, result;
    unsigned packets,decoded;
    uint64_t stream_id;
    struct cp103 *player;
    uint8_t input[4096];
    size_t off,len;
};

/* Never reuse a previous SETUP id for a later connection. */
static uint64_t next_stream_id(void)
{
    static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
    static uint64_t counter;
    uint64_t id;
    pthread_mutex_lock(&lock);
    id=++counter;
    pthread_mutex_unlock(&lock);
    return id;
}
uint64_t cp103_stream_id(const struct cp103_session *s){return s?s->stream_id:0;}
struct cp103_session *cp103_session_new(void)
{
    struct cp103_session *s=calloc(1,sizeof *s);
    if(s && pthread_mutex_init(&s->lock,NULL)){free(s);return NULL;}
    if(s) s->listener=s->fd=-1;
    return s;
}
struct cp103 *cp103_player(struct cp103_session *s){return s->player;}
void cp103_stop(struct cp103_session *s)
{
    if(!s) return;
    if(s->running){
        pthread_mutex_lock(&s->lock);
        s->stopping=1;
        pthread_mutex_unlock(&s->lock);
        pthread_join(s->thread,NULL);
        s->running=0;
    }
    if(s->player){
        struct cp103_stats d=cp103_stats(s->player);
        say("[CP103] end packets=%u decoded=%u apac6=%u apac8=%u aac=%u active=0x%02X result=%d",
            s->packets,s->decoded,d.apac,d.apac8,d.aac,d.mask,s->result);
        say("[CP103] render counters: late=%llu empty=%llu rendered=%llu wait_calls=%llu wait_total_us=%llu wait_max_us=%llu",
            (unsigned long long)d.late,(unsigned long long)d.empty,(unsigned long long)d.rendered,
            (unsigned long long)d.wait_calls,(unsigned long long)d.wait_total_us,(unsigned long long)d.wait_max_us);
    }
    if(s->fd>=0) net_close(s->fd);
    if(s->listener>=0) net_close(s->listener);
    cp103_close(s->player);
    s->fd=s->listener=-1;
    s->player=NULL;
    s->stream_id=0;
    memset(s->input,0,sizeof s->input);
    s->off=s->len=0;
}
void cp103_session_free(struct cp103_session *s)
{
    cp103_stop(s);
    if(s) pthread_mutex_destroy(&s->lock);
    free(s);
}

static struct bp *array(struct bp *d,const char *name)
{
    struct bp *a=(struct bp*)bp_get(d,name);
    if(!a) return bp_set(d,name,bp_array());
    return a->type==BP_ARRAY?a:NULL;
}
int cp103_negotiate(struct cp103_session *s,const struct bp *request,struct bp *reply)
{
    const struct bp *f=bp_get(request,"features");
    unsigned i;
    if(s->player) return -1;
    s->negotiated=0;
    for(i=0;f && f->type==BP_ARRAY && i<f->n;i++){
        struct bp *v=f->items[i];
        if(v->type==BP_STR && !strcmp(v->s,"mainBuffered")){
            if(!bp_add(array(reply,"enabledFeatures"),bp_str("mainBuffered"))) return -1;
            say("[CP103] control mainBuffered=1 enabled=1");
            return s->negotiated=1;
        }
    }
    say("[CP103] control mainBuffered=0 enabled=0");
    return 0;
}

int cp103_info(struct cp103_session *s,struct bp *info)
{
    struct bp *d,*a,*mbi;
    if(!s->negotiated) return 0;
    d=bp_add(array(info,"audioFormats"),bp_dict());
    if(!d || !bp_set(d,"type",bp_int(103)) || !bp_set(d,"audioType",bp_str("media")) ||
       !bp_set(d,"audioOutputFormats",bp_int(0x400000))) return -1;
    a=bp_set(d,"audioOutputFormatsExtended",bp_array());
    /* F32 has a stock six-channel amplifier: offer APAC 5.1 + AAC stereo only.
     * Offering 66 (5.1.2) with DCXEnabled previously made iOS label even stereo
     * tracks as Dolby Atmos. With [65,23], the owner has observed both Dolby
     * Atmos and Dolby Audio labels; the label is not determined by the index
     * alone. DCXEnabled stays true so a supported app may deliver an Atmos
     * rendition rendered by the phone into 5.1 APAC. */
    if(!a || !bp_add(a,bp_int(65)) || !bp_add(a,bp_int(23)) ||
       !(mbi=bp_set(info,"mainBufferedInfo",bp_dict())) ||
       !bp_set(mbi,"DCXEnabled",bp_bool(1))) return -1;
    return 1;
}

int cp103_listen(struct cp103_session *s,const struct bp *st,const uint8_t slots[6],struct bp *answer)
{
    unsigned short port=0;
    uint64_t stream_id;
    struct cp103 *p;
    int fd;
    if(!s->negotiated || s->player) return -1;
    p=cp103_setup(st,slots);
    if(!p) return -1;
    stream_id=next_stream_id();
    fd=net_tcp_listen(0,&port);
    if(fd<0 || !port || !bp_set(answer,"type",bp_int(103)) ||
       !bp_set(answer,"dataPort",bp_int(port)) ||
       !bp_set(answer,"audioBufferSize",bp_int(CP103_BYTES)) ||
       !bp_set(answer,"arrivalToRenderLatencyMs",bp_int(0)) ||
       !bp_set(answer,"streamID",bp_uint(stream_id))){
        if(fd>=0) net_close(fd);
        cp103_close(p);
        return -1;
    }
    cp103_buffered(p);
    s->stream_id=stream_id;
    s->listener=fd;
    s->player=p;
    return 0;
}

int cp103_receive(struct cp103_session *s,int timeout_ms)
{
    int rc;
    size_t used;
    if(!s->player || timeout_ms<=0) return CP103_WIRE;
    if(s->fd<0){
        if(s->listener<0) return CP103_EOF;
        rc=net_accept(s->listener,NULL,timeout_ms);
        if(rc==-2) return CP103_MORE;
        if(rc<0) return CP103_WIRE;
        s->fd=rc;
        say("[CP103] tcp connected");
        net_close(s->listener);
        s->listener=-1;
    }
    if(s->off==s->len){
        rc=net_recv(s->fd,s->input,sizeof s->input,timeout_ms);
        if(rc==-2) return CP103_MORE;
        if(rc<0) return CP103_WIRE;
        if(!rc){
            net_close(s->fd);
            s->fd=-1;
            return cp103_partial(s->player)?CP103_WIRE:CP103_EOF;
        }
        s->len=(size_t)rc;
        s->off=0;
    }
    pthread_mutex_lock(&s->lock);
    rc=cp103_feed(s->player,cp103_epoch(s->player),s->input+s->off,s->len-s->off,&used);
    if(rc==CP103_FRAME && ++s->packets==1) say("[CP103] first packet accepted");
    pthread_mutex_unlock(&s->lock);
    s->off+=used;
    return rc;
}
/* Only the receiver owns sockets. Never wait for TCP with the PCM lock held.
 * Stop/join before closing, even after EOF. Drain queued audio after EOF. */
static void *receive_audio(void *arg)
{
    struct cp103_session *s=arg;
    int eof=0;
    unsigned last=0,mask=0,changes=0;
    struct timespec start,until;
    const int timed=!clock_gettime(CLOCK_THREAD_CPUTIME_ID,&start);
    for(;;){
        int rc,out;
        pthread_mutex_lock(&s->lock);
        if(s->stopping){pthread_mutex_unlock(&s->lock);break;}
        out=cp103_decode_next(s->player);
        if(out==CP103_FRAME){
            unsigned active;
            const unsigned format=cp103_decoder_format(s->player,&active);
            ++s->decoded;
            if(format && ((last!=format && changes<32) || mask!=active || s->decoded%512==0)){
                struct cp103_stats d=cp103_stats(s->player);
                if (timed && s->decoded%512==0 && !clock_gettime(CLOCK_THREAD_CPUTIME_ID,&until)) {
                    long long ns=(long long)(until.tv_sec-start.tv_sec)*1000000000LL+until.tv_nsec-start.tv_nsec;
                    say("[CP103] receiver CPU us=%lld frames=%u",ns/1000,s->decoded);
                }
                if(last!=d.last) changes++;
                last=d.last; mask=d.mask;
                say("[CP103] pcm index=%u codec=%s channels=%d rate=48000 apac6=%u apac8=%u aac=%u active=0x%02X",
                    d.last,(d.last==65 || d.last==66)?"APAC":"AAC",d.last==65?6:(d.last==66?8:2),
                    d.apac,d.apac8,d.aac,d.mask);
                say("[CP103] render counters: late=%llu empty=%llu rendered=%llu wait_calls=%llu wait_total_us=%llu wait_max_us=%llu",
                    (unsigned long long)d.late,(unsigned long long)d.empty,(unsigned long long)d.rendered,
                    (unsigned long long)d.wait_calls,(unsigned long long)d.wait_total_us,(unsigned long long)d.wait_max_us);
            }
        }
        if(out<0 && out!=CP103_STALE){
            say("[CP103] decode failed rc=%d index=%u",out,cp103_stats(s->player).requested);
            s->result=out;
            cp103_render_fail(s->player,out);
            pthread_mutex_unlock(&s->lock);
            break;
        }
        pthread_mutex_unlock(&s->lock);
        if(out==CP103_FRAME || out==CP103_STALE) continue;
        if(eof){sleep_ms(3);continue;}
        rc=cp103_receive(s,5);
        if(rc==CP103_FULL){sleep_ms(3);continue;}
        if(rc==CP103_EOF || rc<0){
            pthread_mutex_lock(&s->lock);
            say("[CP103] receive stopped rc=%d packets=%u",rc,s->packets);
            s->result=rc;
            if(rc<0) cp103_render_fail(s->player,rc);
            pthread_mutex_unlock(&s->lock);
            if(rc<0) break;
            eof=1;
        }
    }
    return NULL;
}
int cp103_start_receiver(struct cp103_session *s)
{
    if(!s || !s->player || s->running) return -1;
    s->stopping=s->result=0;
    s->packets=s->decoded=0;
    if(pthread_create(&s->thread,NULL,receive_audio,s)) return -1;
    s->running=1;
    return 0;
}
int cp103_status(struct cp103_session *s,unsigned *packets,unsigned *decoded)
{
    int rc;
    pthread_mutex_lock(&s->lock);
    *packets=s->packets;
    *decoded=s->decoded;
    rc=s->result;
    pthread_mutex_unlock(&s->lock);
    return rc;
}
int cp103_command(struct cp103_session *s,const char *op,const struct bp *d,struct bp *a,int64_t now)
{
    int rc;
    pthread_mutex_lock(&s->lock);
    rc=s->result<0?-1:cp103_control(s->player,op,d,a,now);
    pthread_mutex_unlock(&s->lock);
    return rc;
}
int cp103_output(struct cp103_session *s,int64_t now,int16_t *pcm,size_t n,unsigned *format)
{
    return cp103_render_output(s->player,now,pcm,n,format);
}
#ifdef CP103_TEST
struct cp103_test_race {
    struct cp103_session *s;
    pthread_mutex_t gate;
    pthread_cond_t cv;
    int producer_ready,flush_started,release,flush_rc;
};
static float cp103_test_wave[1024][6];
static void *cp103_test_producer(void *arg)
{
    struct cp103_test_race *t=arg;
    pthread_mutex_lock(&t->s->lock);
    pthread_mutex_lock(&t->gate);
    t->producer_ready=1;pthread_cond_broadcast(&t->cv);
    while(!t->release)pthread_cond_wait(&t->cv,&t->gate);
    pthread_mutex_unlock(&t->gate);
    cp103_test_pcm(t->s->player,cp103_test_wave[0],1024);
    pthread_mutex_unlock(&t->s->lock);
    return NULL;
}
static void *cp103_test_flusher(void *arg)
{
    struct cp103_test_race *t=arg;
    struct bp *d=bp_dict(),*a=bp_dict();
    pthread_mutex_lock(&t->gate);
    t->flush_started=1;pthread_cond_broadcast(&t->cv);
    pthread_mutex_unlock(&t->gate);
    t->flush_rc=cp103_command(t->s,"FLUSHBUFFERED",d,a,1000000);
    bp_free(d);bp_free(a);
    return NULL;
}
int cp103_test_concurrent_flush(struct cp103_session *s)
{
    struct cp103_test_race t;
    struct bp *d=bp_dict(),*a=bp_dict();
    pthread_t producer,flusher;
    int16_t pcm[256*8];
    int rc,nonzero=0;
    unsigned i;
    memset(&t,0,sizeof t);t.s=s;
    pthread_mutex_init(&t.gate,NULL);pthread_cond_init(&t.cv,NULL);
    for(i=0;i<1024;i++)cp103_test_wave[i][1]=cp103_test_wave[i][2]=0.25f;
    cp103_test_pcm(s->player,cp103_test_wave[0],1024);
    bp_set(d,"rate",bp_int(1));
    if(cp103_command(s,"SETRATE",d,a,1000000))return -1;
    if(pthread_create(&producer,NULL,cp103_test_producer,&t))return -1;
    pthread_mutex_lock(&t.gate);
    while(!t.producer_ready)pthread_cond_wait(&t.cv,&t.gate);
    pthread_mutex_unlock(&t.gate);
    if(pthread_create(&flusher,NULL,cp103_test_flusher,&t))return -1;
    pthread_mutex_lock(&t.gate);
    while(!t.flush_started)pthread_cond_wait(&t.cv,&t.gate);
    pthread_mutex_unlock(&t.gate);
    rc=cp103_output(s,1000000,pcm,256,NULL);
    for(i=0;i<256*8;i++)if(pcm[i])nonzero=1;
    pthread_mutex_lock(&t.gate);t.release=1;pthread_cond_broadcast(&t.cv);pthread_mutex_unlock(&t.gate);
    pthread_join(producer,NULL);pthread_join(flusher,NULL);
    if(rc!=256 || !nonzero || t.flush_rc || cp103_pull(s->player,pcm,256))return -1;
    pthread_mutex_lock(&s->lock);cp103_flush(s->player);pthread_mutex_unlock(&s->lock);
    pthread_cond_destroy(&t.cv);pthread_mutex_destroy(&t.gate);bp_free(d);bp_free(a);
    return 0;
}
/* Exercise the exact contention branch without running a receiver thread. */
int cp103_test_contention(struct cp103_session *s)
{
    int16_t pcm[8*8];
    size_t i;
    int rc;
    memset(pcm,1,sizeof pcm);
    pthread_mutex_lock(&s->lock);
    rc=cp103_output(s,0,pcm,8,NULL);
    pthread_mutex_unlock(&s->lock);
    if(rc) return -1;
    for(i=0;i<8*8;i++) if(pcm[i]) return -1;
    return 0;
}
/* Only for the offline mock. Inject after decoding at the APAC channel order. */
void replay_inject_channel(struct cp103_session *s,unsigned channel)
{
    static float pulse[1024][6];
    pthread_mutex_lock(&s->lock);
    cp103_flush(s->player);
    memset(pulse,0,sizeof pulse);
    pulse[256][channel]=0.5f;
    cp103_test_pcm(s->player,pulse[0],1024);
    pthread_mutex_unlock(&s->lock);
}
#endif
