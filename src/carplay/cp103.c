/* Buffered media decoder. No device access. */
#include "cp103.h"
#include "cp_bplist.h"
#include "apac_bridge.h"
#include "apap_crypto.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <pthread.h>
#include <time.h>
#include "neaacdec.h"
#include "apap_lifecycle.h"

#define CAP 4096u
#define TAPS 64
#define RECORD 65536
struct cp103 {
    /* Producer lock belongs to session. The renderer never takes it. */
    pthread_mutex_t render_lock;
    int render_failed, render_playing;
    int64_t next_us;
    unsigned sub_us;
    uint64_t wait_total_us,wait_max_us,wait_calls;
    spa_apap_framer_t wire;
    spa_apac_decoder_t *decoder;
    unsigned epoch, phase, pos, rd, count;
    int failed, buffered;
    spa_apap_lifecycle_t pending;
    NeAACDecHandle aac;
    unsigned format, initial, seq, switches;
    struct cp103_stats stats;
    int64_t cursor, pts[CAP], last_end;
    unsigned serial[CAP], stamp[CAP];
    uint8_t queued_format[CAP]; /* decoder may already be on the next track */
    int have_time;
    int64_t anchor_us, anchor_tick;
    unsigned long long timeline;
    int anchored;
    int64_t resume_tick;
    uint64_t late, empty, rendered;
    uint8_t key[32], slots[6], frame[RECORD], plain[RECORD+16], cookie[4096];
    size_t cookie_len;
    float pcm[1024*8], fir[147][TAPS], hist[TAPS][6];
    int16_t queue[CAP][8];
    struct { int16_t pcm[8]; int64_t pts; unsigned serial,stamp; } staged[1024];
};

/* Called only on a validated session stream dictionary. No keys in logs. */
struct cp103 *cp103_setup(const struct bp *st,const uint8_t slots[6])
{
    const struct bp *key, *apap;
    const char *role;
    long long index,mask;
    if(!st || st->type!=BP_DICT) return NULL;
    role=bp_text(st,"audioType");
    key=bp_get(st,"shk");
    apap=bp_get(st,"packetFormatAPAP");
    index=bp_num_or(st,"audioFormatIndex",-1);
    mask=bp_num_or(st,"audioFormat",-1);
    if(!role || strcmp(role,"media") || !key || key->type!=BP_DATA || key->n!=32 ||
       !apap || apap->type!=BP_BOOL || !apap->u ||
       bp_num_or(st,"type",-1)!=103 || bp_num_or(st,"spf",-1)!=1024 ||
       bp_num_or(st,"isMedia",1)!=1 ||
       !((index==66 && mask==0) || (index==65 && mask==0) || (index==23 && mask==0x800000))) return NULL;
    return cp103_open(103,(unsigned)index,key->d,slots);
}

static void filters(struct cp103 *s)
{
    /* Blackman-windowed sinc at 20 kHz. Causal, shared phase for all channels.
       When output is due the input cursor overshoot is phase/147 samples. */
    const double pi=3.141592653589793;
    int p,k;
    for(p=0;p<147;p++){
        double sum=0;
        for(k=0;k<TAPS;k++){
            double x=k-31-p/147.0, a=2*pi*k/(TAPS-1);
            double c=(x==0?5.0/6:sin(pi*x*5/6)/(pi*x))*(.42-.5*cos(a)+.08*cos(2*a));
            s->fir[p][k]=(float)c;
            sum+=c;
        }
        for(k=0;k<TAPS;k++) s->fir[p][k]/=(float)sum;
    }
}

struct cp103 *cp103_open(unsigned type,unsigned format,const uint8_t key[32],const uint8_t slots[6])
{
    unsigned i,mask=0;
    struct cp103 *s;
    if(type!=103 || (format!=66 && format!=65 && format!=23) || !key || !slots) return NULL;
    for(i=0;i<6;i++){
        if(slots[i]>=8 || (mask & (1u<<slots[i]))) return NULL;
        mask|=1u<<slots[i];
    }
    s=calloc(1,sizeof *s);
    if(!s) return NULL;
    if(pthread_mutex_init(&s->render_lock,NULL)){free(s);return NULL;}
    s->next_us=-1;
    memcpy(s->key,key,32);
    memcpy(s->slots,slots,6);
    s->initial=format;
    filters(s);
    cp103_flush(s);
    return s;
}

/* Called by the decoder owner with the session lock held. Do not contend
 * with the mixer for timing statistics unless a log line is due. */
unsigned cp103_decoder_format(const struct cp103 *s,unsigned *mask) {
    *mask=s->stats.mask;
    return s->stats.last;
}
struct cp103_stats cp103_stats(const struct cp103 *s){
    struct cp103_stats d=s->stats;
    pthread_mutex_lock((pthread_mutex_t *)&s->render_lock);
    d.late=s->late; d.empty=s->empty; d.rendered=s->rendered;
    d.wait_total_us=s->wait_total_us;d.wait_max_us=s->wait_max_us;d.wait_calls=s->wait_calls;
    pthread_mutex_unlock((pthread_mutex_t *)&s->render_lock);
    return d;
}
unsigned cp103_epoch(struct cp103 *s){return s->epoch;}
unsigned cp103_flush(struct cp103 *s)
{
    if(s->decoder) spa_apac_reset(s->decoder);
    if(s->aac){NeAACDecClose(s->aac);s->aac=NULL;}
    s->have_time=0;
    s->format=s->initial;
    s->cursor=0;
    pthread_mutex_lock(&s->render_lock);
    s->anchored=0; s->resume_tick=0; s->next_us=-1; s->sub_us=0; s->render_failed=0;
    s->render_playing=!s->buffered;
    s->rd=s->count=0;
    pthread_mutex_unlock(&s->render_lock);
    spa_apap_lifecycle_dispose(&s->pending);
    spa_apap_lifecycle_init(&s->pending,CP103_BYTES);
    spa_apap_lifecycle_set_rate(&s->pending,!s->buffered);
    spa_apap_framer_init(&s->wire,s->frame,sizeof s->frame);
    s->failed=0;
    s->phase=s->pos=0;
    memset(s->hist,0,sizeof s->hist);
    return ++s->epoch;
}

static int setup(struct cp103 *s,const uint8_t *cookie,size_t n)
{
    spa_apac_stream_info_t info;
    uint32_t ch,len,hz,want_ch,want_tag;
    int info_rc;
    memset(&info,0,sizeof info);
    if(!n || n>sizeof s->cookie) return 0;
    if(s->decoder) return n==s->cookie_len && !memcmp(s->cookie,cookie,n);
    if(spa_apac_create(cookie,n,&s->decoder,&ch,&len,&hz)) return 0;
    want_ch=s->format==66?8:6;
    want_tag=s->format==66?0x00c20008:0x007c0006;
    info_rc=spa_apac_get_info(s->decoder,&info);
    if(ch!=want_ch || len!=1024 || hz!=48000 || info_rc
       || info.channelLayoutTag!=want_tag || (info.hasRemap && s->format!=66)){
        fprintf(stderr,"[CP103] setup failed format=%u want=%u/%08x got=%u/%08x len=%u hz=%u remap=%u info_rc=%d\n",
            s->format,(unsigned)want_ch,(unsigned)want_tag,(unsigned)ch,
            (unsigned)info.channelLayoutTag,(unsigned)len,(unsigned)hz,(unsigned)info.hasRemap,info_rc);
        spa_apac_destroy(s->decoder);
        s->decoder=NULL;
        return 0;
    }
    memcpy(s->cookie,cookie,n);
    s->cookie_len=n;
    return 1;
}

static void convert(struct cp103 *s,const float *pcm,size_t n)
{
    static const unsigned from[6]={1,2,0,5,3,4}; /* L R C LFE Ls Rs */
    unsigned staged=0;
    for(;n;n--,pcm+=6){
        unsigned c,k;
        int16_t *out;
        float y[6]={0};
        s->pos=(s->pos+1)%TAPS;
        memcpy(s->hist[s->pos],pcm,6*sizeof(float));
        s->cursor+=147;
        s->phase+=147;
        if(s->phase<160) continue;
        s->phase-=160;
        for(k=0;k<TAPS;k++){
            const float *x=s->hist[(s->pos+TAPS-k)%TAPS];
            float gain=s->fir[s->phase][k];
            for(c=0;c<6;c++) y[c]+=gain*x[c];
        }
        /* Integer timebase 7,056,000 Hz. One output frame = 160 ticks. */
        k=staged++;
        s->staged[k].pts=s->cursor-s->phase-160;
        s->staged[k].serial=s->seq;
        s->staged[k].stamp=(uint32_t)(s->last_end-1024);
        out=s->staged[k].pcm;
        memset(out,0,8*sizeof *out);
        for(c=0;c<6;c++){
            float v=y[from[c]]*32768.0f;
            out[s->slots[c]]=v!=v?0:v>=32767?32767:v<=-32768?-32768:(int16_t)(v+(v<0?-.5f:.5f));
        }
    }
    pthread_mutex_lock(&s->render_lock);
    for(unsigned j=0;j<staged;j++){
        unsigned k=(s->rd+s->count++)%CAP;
        s->pts[k]=s->staged[j].pts;
        s->serial[k]=s->staged[j].serial;
        s->stamp[k]=s->staged[j].stamp;
        s->queued_format[k]=(uint8_t)s->format;
        memcpy(s->queue[k],s->staged[j].pcm,sizeof s->queue[k]);
    }
    pthread_mutex_unlock(&s->render_lock);
}

static int stereo(struct cp103 *s,const uint8_t *audio,size_t n)
{
    NeAACDecFrameInfo info;
    const int32_t *pcm;
    size_t i;
    if(!s->aac){
        uint8_t asc[2]={0x11,0x90}; /* MPEG-4 AAC LC, 48 kHz, stereo */
        unsigned long hz=0;
        unsigned char channels=0;
        NeAACDecConfiguration local, *config=&local;
        s->aac=NeAACDecOpen();
        if(!s->aac) return -1;
        local=*NeAACDecGetCurrentConfiguration(s->aac);
        config->defObjectType=LC;
        config->defSampleRate=48000;
        config->outputFormat=FAAD_FMT_32BIT;
        config->downMatrix=0;
        /* Fixed-point builds can reject the default MAIN profile. */
        if(NeAACDecSetConfiguration(s->aac,config)!=1 ||
           NeAACDecInit2(s->aac,asc,2,&hz,&channels)<0 || hz!=48000 || channels!=2) {
            return -1;
        }
    }
    memset(&info,0,sizeof info);
    pcm=NeAACDecDecode(s->aac,&info,(unsigned char*)audio,(unsigned long)n);
    if(info.error || info.bytesconsumed!=n) return -1;
    if(!info.samples) return 0; /* FAAD priming */
    if(!pcm || info.channels!=2 || info.samples!=2048 || info.samplerate!=48000) return -1;
    memset(s->pcm,0,sizeof s->pcm);
    for(i=0;i<1024;i++){
        s->pcm[6*i+1]=pcm[2*i]/2147483648.0f;
        s->pcm[6*i+2]=pcm[2*i+1]/2147483648.0f;
    }
    return 1024;
}

static void reset_history(struct cp103 *s)
{
    if(s->aac){NeAACDecClose(s->aac);s->aac=NULL;}
    if(s->decoder) spa_apac_reset(s->decoder);
    memset(s->hist,0,sizeof s->hist);
    s->pos=0;
}
/* APAC index 66 (5.1.2) emits declared order L,R,C,LFE,Ls,Rs,TFL,TFR (DOLBY_ATMOS.md).
 * The F32 amplifier is 5.1: fold to the 6-channel decoder order C,L,R,Ls,Rs,LFE
 * using Pioneer's 5.1 fold: LFE*0.5, Ls+=0.5*TFL, Rs+=0.5*TFR. */
static void fold_512(struct cp103 *s,unsigned frames)
{
    unsigned f;
    for(f=0;f<frames;f++){
        const float *src=s->pcm+8*f;
        float *dst=s->pcm+6*f;
        float l=src[0],r=src[1],c=src[2],lfe=src[3],ls=src[4],rs=src[5],tfl=src[6],tfr=src[7];
        dst[0]=c;
        dst[1]=l;
        dst[2]=r;
        dst[3]=ls+0.5f*tfl;
        dst[4]=rs+0.5f*tfr;
        dst[5]=0.5f*lfe;
    }
}
static uint64_t be(const uint8_t *p,unsigned n)
{
    uint64_t v=0;
    while(n--) v=(v<<8)|*p++;
    return v;
}
/* APAP and RTSP timestamps can use different scales. Normalize both to 48 kHz. */
static int sample_time(int64_t value,int64_t scale,int64_t *samples)
{
    const int64_t limit=1LL<<48;
    int64_t whole,frac,result;
    if(scale<=0 || scale>INT32_MAX)return -1;
    whole=value/scale;
    if(whole < -limit/48000-1 || whole > limit/48000+1)return -1;
    frac=(value%scale)*48000;
    result=whole*48000+frac/scale;
    if(frac<0 && frac%scale)result--;
    if(result < -limit || result > limit)return -1;
    *samples=result;
    return 0;
}
static int decode_packet(struct cp103 *s,const uint8_t *data,size_t bytes)
{
    spa_apap_extension_t ext;
    size_t start,frames,n=bytes-16;
    uint32_t decoded=0;
    const uint8_t *audio=data+16;
    int64_t pts,scale=(int64_t)be(data+9,4);
    unsigned format=s->format;
    if(sample_time((int64_t)be(data+1,8),scale,&pts)){
        fprintf(stderr,"[CP103] format: bad timestamp value=%lld scale=%lld bytes=%u format=%u\n",
            (long long)be(data+1,8),(long long)scale,(unsigned)bytes,s->format);
        return CP103_FORMAT;
    }
    /* A nanosecond timestamp rounded down can land one sample before the
     * expected boundary. Keep contiguous packets on the same sample grid. */
    if(s->have_time && scale!=48000 && pts>=s->last_end-1 && pts<=s->last_end+1)
        pts=s->last_end;
    memset(&ext,0,sizeof ext);
    if(data[0]==SPA_APAP_AAD_EXTENSION &&
       !spa_apap_parse_extension(audio,n,&ext,&audio,&n)) return CP103_WIRE;
    /* A state-only extension with no TLV fields and no audio is a valid
     * packet. Its sequence was already consumed by the lifecycle queue; it
     * does not advance the audio timeline or reset the decoder. Restrict
     * this case to the observed single zero terminator, so metadata-bearing
     * packets are not silently discarded. */
    if(data[0]==SPA_APAP_AAD_EXTENSION && bytes==17 && data[16]==0 && !n)
        return CP103_FRAME;
    if((ext.hasSamplesPerFrame && ext.samplesPerFrame!=1024) || !n){
        fprintf(stderr,"[CP103] format: bad payload samplesPerFrame=%lld has=%u n=%u bytes=%u ext=0x%x\n",
            (long long)ext.samplesPerFrame,(unsigned)ext.hasSamplesPerFrame,(unsigned)n,
            (unsigned)bytes,(unsigned)ext.magicCookieLength);
        return CP103_FORMAT;
    }
    if(ext.hasFormatIndex){
        s->stats.requested=(unsigned)ext.formatIndex;
        if(ext.formatIndex!=66 && ext.formatIndex!=65 && ext.formatIndex!=23){
            fprintf(stderr,"[CP103] format: unsupported ext format=%lld\n",(long long)ext.formatIndex);
            return CP103_FORMAT;
        }
        format=(unsigned)ext.formatIndex;
    }
    s->stats.requested=format;
    if(s->have_time && pts!=s->last_end){
        if(pts<s->last_end) return CP103_STALE;
        reset_history(s);
        s->phase=0;
    }
    if(format!=s->format){
        if((format==66 || s->format==66) && s->decoder){
            spa_apac_destroy(s->decoder);
            s->decoder=NULL;
            s->cookie_len=0;
        }
        reset_history(s);
        s->format=format;
        s->switches++;
    }
    if(format==65 || format==66){
        if(ext.magicCookie && !setup(s,ext.magicCookie,ext.magicCookieLength)){
            fprintf(stderr,"[CP103] format: setup failed format=%u cookie=%u existing=%d cookie_len=%u\n",
                s->format,(unsigned)ext.magicCookieLength,s->decoder!=NULL,(unsigned)s->cookie_len);
            return CP103_FORMAT;
        }
        if(!s->decoder){
            fprintf(stderr,"[CP103] format: no decoder format=%u cookie=%u\n",
                s->format,(unsigned)ext.magicCookieLength);
            return CP103_FORMAT;
        }
        if(spa_apac_decode_f32(s->decoder,audio,n,s->pcm,8192,&decoded) || decoded!=1024)
            return CP103_DECODE;
        if(format==66) fold_512(s,decoded);
    }else{
        int got=stereo(s,audio,n);
        if(got<0) return CP103_DECODE;
        decoded=(uint32_t)got;
    }
    s->have_time=1;
    if(decoded){
        s->stats.last=format;
        if(format==65 || format==66){
            unsigned j;
            if(format==65) s->stats.apac++; else s->stats.apac8++;
            /* After the 66 fold: decoder order C,L,R,Ls,Rs,LFE. Activity above -60 dBFS. */
            for(j=0;j<decoded*6 && s->stats.mask!=63;j++)
                if(fabsf(s->pcm[j])>0.001f)s->stats.mask|=1u<<(j%6);
        }else s->stats.aac++;
    }
    s->last_end=pts+1024;
    spa_apap_trim_window(&ext,48000,decoded,&start,&frames);
    s->cursor=(pts+(int64_t)start)*147;
    convert(s,s->pcm+6*start,frames);
    return CP103_FRAME;
}

void cp103_buffered(struct cp103 *s)
{
    s->buffered=1;
    pthread_mutex_lock(&s->render_lock);
    spa_apap_lifecycle_set_rate(&s->pending,0);
    s->render_playing=0;
    pthread_mutex_unlock(&s->render_lock);
}
int cp103_partial(struct cp103 *s){return s->wire.headerFill!=0 || s->wire.remaining!=0;}
size_t cp103_pending(struct cp103 *s){return s->pending.queued_packets;}
unsigned cp103_switches(struct cp103 *s){return s->switches;}

int cp103_decode_next(struct cp103 *s)
{
    size_t n;
    int rc;
    uint32_t seq;
    const uint8_t *data;
    if(s->failed) return s->failed;
    pthread_mutex_lock(&s->render_lock);
    rc=(CAP-s->count<941);
    pthread_mutex_unlock(&s->render_lock);
    if(rc) return CP103_FULL;
    data=spa_apap_lifecycle_take(&s->pending,&n,&seq,NULL);
    if(!data) return CP103_MORE;
    s->seq=seq;
    rc=decode_packet(s,data,n);
    spa_apap_lifecycle_finish(&s->pending,0);
    if(rc<0 && rc!=CP103_STALE){
        s->failed=rc;
        pthread_mutex_lock(&s->render_lock);s->render_failed=rc;pthread_mutex_unlock(&s->render_lock);
    }
    return rc;
}

static int record(struct cp103 *s,const uint8_t *packet,size_t nb)
{
    size_t n;
    int variant,rc;
    int64_t pts;
    if(!spa_apap_open(s->key,packet,nb,s->plain+16,RECORD,&n,&variant)) return CP103_AUTH;
    if(sample_time((int64_t)be(packet,8),(int64_t)be(packet+8,4),&pts)){
        fprintf(stderr,"[CP103] record: bad timestamp value=%lld scale=%lld\n",
            (long long)be(packet,8),(long long)be(packet+8,4));
        return CP103_FORMAT;
    }
    s->plain[0]=(uint8_t)variant;
    memcpy(s->plain+1,packet,15);
    rc=spa_apap_lifecycle_enqueue(&s->pending,s->plain,n+16,(uint32_t)be(packet+12,3),(uint32_t)pts,NULL);
    if(rc<0) return CP103_WIRE;
    if(!rc) return CP103_MORE;
    return s->buffered?CP103_FRAME:cp103_decode_next(s);
}

int cp103_feed(struct cp103 *s,unsigned epoch,const uint8_t *buf,size_t n,size_t *used)
{
    const uint8_t *packet;
    size_t nb;
    int rc;
    *used=0;
    if(epoch!=s->epoch) return CP103_STALE;
    if(s->failed) return s->failed;
    pthread_mutex_lock(&s->render_lock);
    rc=(!s->buffered && CAP-s->count<941);
    pthread_mutex_unlock(&s->render_lock);
    if(rc || spa_apap_lifecycle_saturated(&s->pending)
       || s->pending.queued_packets>=65536) return CP103_FULL;
    rc=spa_apap_framer_push(&s->wire,buf,n,used,&packet,&nb);
    if(rc>0) rc=record(s,packet,nb);
    if(rc<0 && rc!=CP103_STALE){
        s->failed=rc;
        pthread_mutex_lock(&s->render_lock);s->render_failed=rc;pthread_mutex_unlock(&s->render_lock);
    }
    return rc;
}

size_t cp103_pull(struct cp103 *s,int16_t *out,size_t frames)
{
    size_t i;
    pthread_mutex_lock(&s->render_lock);
    for(i=0;i<frames && s->count;i++,out+=8){
        memcpy(out,s->queue[s->rd],8*sizeof *out);
        s->rd=(s->rd+1)%CAP;
        s->count--;
    }
    if(i<frames) memset(out,0,(frames-i)*8*sizeof *out);
    pthread_mutex_unlock(&s->render_lock);
    return i;
}

void cp103_close(struct cp103 *s)
{
    if(s){
        volatile uint8_t *key=s->key;
        unsigned i;
        spa_apap_lifecycle_dispose(&s->pending);
        if(s->aac) NeAACDecClose(s->aac);
        if(s->decoder) spa_apac_destroy(s->decoder);
        for(i=0;i<32;i++) key[i]=0;
        pthread_mutex_destroy(&s->render_lock);
        free(s);
    }
}
#ifdef CP103_TEST
void cp103_test_pcm(struct cp103 *s,const float *p,size_t n){if(n<=1024 && CAP-s->count>=941)convert(s,p,n);}
void cp103_test_fold(struct cp103 *s,const float *p,size_t n){
    if(n<=1024){memcpy(s->pcm,p,n*8*sizeof(float));fold_512(s,(unsigned)n);}
}
const float *cp103_last_pcm(struct cp103 *s){return s->pcm;}
#endif

/* Clock input is synchronized network time in microseconds, supplied by owner.
 * Use integer deltas, never multiply an absolute Unix timestamp by sample rate. */
static int64_t ticks(int64_t us)
{
    return (us/1000000)*7056000+(us%1000000)*7056/1000;
}

static int range_end(const struct bp *d,const char *sk,const char *vk,const char *tk,
                     int *hs,uint32_t *seq,int *ht,uint32_t *rtp)
{
    const struct bp *v=bp_get(d,sk);
    if(v){
        if(v->type!=BP_INT || v->u>0xffffff) return -1;
        *hs=1; *seq=(uint32_t)v->u;
    }
    v=bp_get(d,vk);
    if(v){
        int64_t samples;
        if(v->type!=BP_INT || sample_time((int64_t)v->u,bp_num_or(d,tk,-1),&samples))return -1;
        *ht=1; *rtp=(uint32_t)samples;
    }else if(bp_get(d,tk)) return -1;
    return 0;
}
static int flush_range(struct cp103 *s,const struct bp *d)
{
    spa_apap_flush_range_t r;
    unsigned i,kept=0;
    memset(&r,0,sizeof r);
    if(range_end(d,"flushFromSeq","flushFromMediaTimeValue","flushFromMediaTimeScale",
       &r.have_from_sequence,&r.from_sequence,&r.have_from_rtp,&r.from_rtp) ||
       range_end(d,"flushUntilSeq","flushUntilMediaTimeValue","flushUntilMediaTimeScale",
       &r.have_until_sequence,&r.until_sequence,&r.have_until_rtp,&r.until_rtp)) return -1;
    if(bp_get(d,"flushFromTS") || bp_get(d,"flushUntilTS")) return -1;
    if(s->pending.pending_flush_count>=64 || !spa_apap_lifecycle_reserve_flush(&s->pending,&r)) return -1;
    spa_apap_lifecycle_begin_flush(&s->pending,&r,NULL,NULL);
    pthread_mutex_lock(&s->render_lock);
    for(i=0;i<s->count;i++){
        unsigned a=(s->rd+i)%CAP,b=(s->rd+kept)%CAP;
        if(spa_apap_flush_range_contains(&r,s->serial[a],s->stamp[a])) continue;
        if(a!=b){
            memcpy(s->queue[b],s->queue[a],sizeof s->queue[a]);
            s->pts[b]=s->pts[a];s->serial[b]=s->serial[a];s->stamp[b]=s->stamp[a];
            s->queued_format[b]=s->queued_format[a];
        }
        kept++;
    }
    s->count=kept;
    if(!d->n){s->anchored=0;s->resume_tick=0;s->render_playing=0;}
    s->next_us=-1; s->sub_us=0;
    pthread_mutex_unlock(&s->render_lock);
    if(!d->n || (s->have_time && spa_apap_flush_range_contains(&r,s->seq,(uint32_t)(s->last_end-1024)))){
        reset_history(s);
        s->phase=s->have_time=0;
    }
    if(!d->n)spa_apap_lifecycle_set_rate(&s->pending,0);
    return 0;
}
static int anchor_reply(struct bp *a,int64_t media,int64_t us,uint64_t id,int start)
{
    uint64_t frac=(uint64_t)(us%1000000)*(UINT64_MAX/1000000);
    if(!bp_set(a,start?"firstAvailableMediaTimeValue":"mediaTimeValue",bp_int(media)) ||
       !bp_set(a,start?"firstAvailableMediaTimeScale":"mediaTimeScale",bp_int(48000)) ||
       !bp_set(a,start?"renderStartNetworkTimeSecs":"networkTimeSecs",bp_int(us/1000000)) ||
       !bp_set(a,start?"renderStartNetworkTimeFrac":"networkTimeFrac",bp_uint(frac)) ||
       !bp_set(a,start?"renderStartNetworkTimeTimelineID":"networkTimeTimelineID",bp_uint(id)) ||
       !bp_set(a,start?"renderStartNetworkTimeFlags":"networkTimeFlags",bp_int(0))) return -1;
    return 0;
}
struct control_candidate {int commit,start,rate; int64_t media,us; uint64_t id;};
static int control_locked(struct cp103 *s,const char *method,const struct bp *d,int64_t now,struct control_candidate *candidate)
{
    int anchored;
    long long rate;
    int64_t media=s->resume_tick/147,us=now;
    uint64_t id=s->timeline;
    const struct bp *v;
    if(!strcmp(method,"GETANCHOR")){
        uint32_t first;
        if(s->anchored && s->pending.playing) media=(s->anchor_tick+ticks(now-s->anchor_us))/147;
        else if(s->count) media=s->pts[s->rd]/147;
        else if(spa_apap_lifecycle_head_rtp(&s->pending,&first)) media=first;
        candidate->media=media; candidate->us=us; candidate->id=id;
        return 0;
    }
    anchored=!strcmp(method,"SETRATEANCHORTIME") || !strcmp(method,"/rateandanchortime");
    if(!anchored && strcmp(method,"SETRATE")) return -1;
    v=bp_get(d,"rate");
    if(!v || (v->type==BP_REAL && v->r!=0 && v->r!=1)) return -1;
    rate=bp_num_or(d,"rate",-1);
    if(rate!=0 && rate!=1) return -1;
    if(rate && anchored){
        const struct bp *frac=bp_get(d,"networkTimeFrac"),*mv=bp_get(d,"mediaTimeValue");
        long long secs=bp_num_or(d,"networkTimeSecs",-1);
        if(!frac || frac->type!=BP_INT || secs<0 || secs>5000000000LL)return -1;
        if(mv || bp_get(d,"mediaTimeScale")){
            if(!mv || mv->type!=BP_INT || sample_time((int64_t)mv->u,bp_num_or(d,"mediaTimeScale",-1),&media))return -1;
        }else{
            const struct bp *rtp=bp_get(d,"rtpTime");
            int64_t near_time=s->count?s->pts[s->rd]/147:media;
            uint32_t first;
            if(!rtp || rtp->type!=BP_INT || rtp->u>UINT32_MAX)return -1;
            if(!s->count && spa_apap_lifecycle_head_rtp(&s->pending,&first))near_time=first;
            media=near_time+(int32_t)((uint32_t)rtp->u-(uint32_t)near_time);
        }
        us=secs*1000000+(int64_t)(((frac->u>>32)*1000000+2147483648ULL)>>32);
        id=(uint64_t)bp_num_or(d,"networkTimeTimelineID",0);
        if(s->anchored && s->timeline!=id) return -1;
    }else if(rate && !anchored){
        /* The iPhone's start SETRATE carries mediaTimeValue/mediaTimeScale (for
         * example 1e9); the live media timeline must become the anchor. Using
         * resume_tick=0 here made every queued APAC frame miss cp103_render. */
        const struct bp *mv=bp_get(d,"mediaTimeValue"),*ms=bp_get(d,"mediaTimeScale"),*rtp=bp_get(d,"rtpTime");
        int64_t input=0,near_time;
        uint32_t first;
        int have_input=0;
        if(mv && ms && mv->type==BP_INT && ms->type==BP_INT &&
           sample_time((int64_t)mv->u,(int64_t)ms->u,&input)==0){
            have_input=1;
        }else if(rtp && rtp->type==BP_INT && rtp->u<=UINT32_MAX){
            near_time=s->count?s->pts[s->rd]/147:0;
            if(!s->count && spa_apap_lifecycle_head_rtp(&s->pending,&first)) near_time=first;
            input=near_time+(int32_t)((uint32_t)rtp->u-(uint32_t)near_time);
            have_input=1;
        }
        if(have_input && input!=0){
            media=input;
        }else{
            /* An explicit zero is sometimes the sender's relative start; if the
             * first queued APAP frame has a real timestamp, anchor to it instead. */
            near_time=s->count?s->pts[s->rd]/147:0;
            if(!s->count && spa_apap_lifecycle_head_rtp(&s->pending,&first)) near_time=first;
            media=near_time?near_time:(have_input?input:s->resume_tick/147);
        }
        us=now;
    }else if(s->anchored && s->pending.playing){
        if(rate){us=s->anchor_us;media=s->anchor_tick/147;}
        else media=(s->anchor_tick+ticks(now-s->anchor_us))/147;
    }
    candidate->media=media; candidate->us=us; candidate->id=id;
    candidate->start=anchored;candidate->rate=(int)rate;candidate->commit=1;
    return 0;
}

int cp103_control(struct cp103 *s,const char *method,const struct bp *d,struct bp *a,int64_t now)
{
    int rc;
    struct control_candidate c;
    unsigned base;
    int start;
    if(!d || d->type!=BP_DICT || !a || a->type!=BP_DICT || now<0 || now>5000000000000000LL) return -1;
    if(!strcmp(method,"FLUSHBUFFERED")){
        if(flush_range(s,d)) return -1;
        return bp_set(a,"status",bp_int(0))?0:-1;
    }
    if(strcmp(method,"GETANCHOR") && strcmp(method,"SETRATE") && strcmp(method,"SETRATEANCHORTIME") && strcmp(method,"/rateandanchortime")) return -1;
    start=!strcmp(method,"SETRATEANCHORTIME") || !strcmp(method,"/rateandanchortime");
    base=a->n;
    /* Preallocate every response node before taking the render lock. A failure
     * cannot commit a transport change. Values are filled in under the lock. */
    if(anchor_reply(a,0,0,0,start) || !bp_set(a,"status",bp_int(0))) return -1;
    memset(&c,0,sizeof c);
    pthread_mutex_lock(&s->render_lock);
    rc=control_locked(s,method,d,now,&c);
    if(!rc){
        uint64_t frac=(uint64_t)(c.us%1000000)*(UINT64_MAX/1000000);
        a->items[base]->u=(uint64_t)c.media;
        a->items[base+1]->u=48000;
        a->items[base+2]->u=(uint64_t)(c.us/1000000);
        a->items[base+3]->u=frac;a->items[base+3]->big=(frac>>63)!=0;
        a->items[base+4]->u=c.id;a->items[base+4]->big=(c.id>>63)!=0;
        a->items[base+5]->u=0;
    }
    if(!rc && c.commit){
        s->timeline=c.id;s->anchor_us=c.us;s->anchor_tick=s->resume_tick=c.media*147;
        s->anchored=1;
        spa_apap_lifecycle_set_rate(&s->pending,c.rate);
        s->render_playing=c.rate!=0;
        s->next_us=-1;s->sub_us=0;
    }
    pthread_mutex_unlock(&s->render_lock);
    return rc;
}

/* Called with the network presentation time of the first frame in the block. */
static int render_locked(struct cp103 *s,int64_t us,int16_t *out,size_t n,unsigned *format)
{
    size_t i;
    int produced=0;
    int64_t t;
    if(!out || n>CAP || us<0 || us>5000000000000000LL) return -1;
    memset(out,0,n*8*sizeof *out);
    if(!s->anchored || !s->render_playing || s->render_failed) return 0;
    t=s->anchor_tick+ticks(us-s->anchor_us);
    for(i=0;i<n;i++,t+=160){
        if(t<s->anchor_tick-80) continue;
        while(s->count && s->pts[s->rd]<t-80){
            s->rd=(s->rd+1)%CAP;s->count--;s->late++;
        }
        if(!s->count || s->pts[s->rd]>=t+80){s->empty++;continue;}
        memcpy(out+8*i,s->queue[s->rd],sizeof s->queue[0]);
        if(format){
            if(!produced) *format=s->queued_format[s->rd];
            else if(*format!=s->queued_format[s->rd]) *format=0;
        }
        s->rd=(s->rd+1)%CAP;s->count--;produced++;s->rendered++;
    }
    return produced;
}

int cp103_render(struct cp103 *s,int64_t us,int16_t *out,size_t n)
{
    int rc;
    pthread_mutex_lock(&s->render_lock);
    rc=render_locked(s,us,out,n,NULL);
    pthread_mutex_unlock(&s->render_lock);
    return rc;
}

int cp103_render_output(struct cp103 *s,int64_t now,int16_t *pcm,size_t n,unsigned *format)
{
    int rc;
    struct timespec begin,end;
    int ok=clock_gettime(CLOCK_MONOTONIC,&begin)==0;
    if(format) *format=0;
    pthread_mutex_lock(&s->render_lock);
    if(ok && clock_gettime(CLOCK_MONOTONIC,&end)==0){
        int64_t ns=(int64_t)(end.tv_sec-begin.tv_sec)*1000000000LL+end.tv_nsec-begin.tv_nsec;
        if(ns>=0){uint64_t us=(uint64_t)ns/1000;s->wait_calls++;s->wait_total_us+=us;if(us>s->wait_max_us)s->wait_max_us=us;}
    }
    if(s->render_failed){rc=s->render_failed;memset(pcm,0,n*8*sizeof *pcm);pthread_mutex_unlock(&s->render_lock);return rc;}
    if(n==256){
        unsigned scaled=256000000u;
        if(s->next_us<0 || now-s->next_us>5805 || s->next_us-now>70000){s->next_us=now;s->sub_us=0;}
        now=s->next_us; scaled+=s->sub_us;
        s->next_us+=scaled/44100; s->sub_us=scaled%44100;
    }
    rc=render_locked(s,now,pcm,n,format);
    pthread_mutex_unlock(&s->render_lock);
    return rc;
}

void cp103_render_fail(struct cp103 *s,int error)
{
    pthread_mutex_lock(&s->render_lock);
    s->render_failed=error;
    pthread_mutex_unlock(&s->render_lock);
}
