/* Offline-only. Real RTSP parser, binary plist, dispatcher and response writer.
 * Pairing and the network clock are supplied by the test. */
int airplay_replay_init(void)
{
#ifdef CP103_FIXTURE
    return 0; /* local simulated lwIP ports only */
#else
    return cp_random_init();
#endif
}
extern struct bp *replay_stream(unsigned, unsigned long long);
extern int replay_send_apac(unsigned short);
#ifdef CP103_FIXTURE
#include <stdarg.h>
void say(const char *fmt,...){
    va_list ap;
    if(strncmp(fmt,"[CP103]",7))return;
    va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);putchar('\n');
}
int tel_mode(void){return 0;}
unsigned tel_nad_rate(void){return 8000;}
int file_read(const char *path,void *buf,unsigned n){return -1;}
int alt_wanted(void){return 0;}
void alt_display(struct bp *displays){}
void cp_step(int rank,const char *fmt,...){}
#endif

static int transact(struct session *s,const char *op,const char *path,struct bp *body,struct bp **out)
{
    struct request q;
    struct response a={0};
    unsigned char wire[4096],*payload,*response;
    unsigned n=0,rn=0;
    int k;
    bp_free(*out);
    *out=NULL;
    payload=body?bp_encode(body,&n):NULL;
    bp_free(body);
    k=snprintf((char*)wire,sizeof wire,"%s %s RTSP/1.0\r\nCSeq: 17\r\nContent-Length: %u\r\n\r\n",op,path,n);
    if(k<0 || (unsigned)k>=sizeof wire || n>sizeof wire-k){free(payload);return -1;}
    if(n) memcpy(wire+k,payload,n);
    free(payload);
    n+=k;
    if(parse_request(wire,n-1,&q)!=0 || parse_request(wire,n,&q)!=(int)n ||
       strcmp(op,q.method) || q.cseq!=17) return -1;
    handle(s,&q,&a);
    response=build_response(&q,&a,&rn);
    free(a.body);
    if(!response || rn<=a.body_n){free(response);return -1;}
    if(a.body_n) *out=bp_decode(response+rn-a.body_n,a.body_n);
    free(response);
    return a.status;
}
static struct bp *offer103(void)
{
    struct bp *d=bp_dict();
    bp_add(bp_set(d,"features",bp_array()),bp_str("mainBuffered"));
    return d;
}
static struct bp *end103(unsigned long long id)
{
    struct bp *d=bp_dict(),*st=bp_add(bp_set(d,"streams",bp_array()),bp_dict());
    bp_set(st,"type",bp_int(103));
    bp_set(st,"streamConnectionID",bp_uint(id));
    return d;
}
#define VERIFY(x) do{if(!(x)){printf("CP103 FAIL RTSP line %d: %s\n",__LINE__,#x);return 1;}}while(0)
extern int replay_more_apac(int);
extern int replay_aac_batch(int,unsigned);
extern int replay_voice(int);
extern int replay_a2i_block(unsigned);
extern int replay_a2i_impulse(unsigned);
extern int replay_a2i_profiles(void);
extern int replay_a2i_before_anchor(void);
extern int replay_a2i_aac(void);
extern void replay_inject_channel(struct cp103_session *,unsigned);
static const int64_t replay_unix_sec=1798387000;
static uint64_t stamp_us(int64_t us)
{
    return ((uint64_t)(us/1000000+2208988800LL)<<32)+(((uint64_t)(us%1000000)<<32)/1000000);
}
static struct bp *speech_event(int mode)
{
    struct bp *d=bp_dict(),*params=bp_set(d,"params",bp_dict());
    struct bp *v=bp_add(bp_set(params,"appStates",bp_array()),bp_dict());
    bp_set(d,"type",bp_str("modesChanged"));
    bp_set(v,"appStateID",bp_int(1));bp_set(v,"speechMode",bp_int(mode));
    return d;
}
static int wait_audio(struct cp103_session *s,unsigned packets,unsigned decoded)
{
    unsigned i,p,d;
    for(i=0;i<1000;i++){
        if(cp103_status(s,&p,&d)<0)return 0;
        if(p>=packets && d>=decoded)return 1;
        sleep_ms(3);
    }
    return 0;
}
static int timing_loop(struct session *s)
{
    struct net_addr dst,from;
    unsigned short port;
    unsigned char frame[32]={0x80,211,0,7},data[32];
    int i,rx=net_udp(0,&port),tx=net_udp(0,&s->ntp_peer_port);
    VERIFY(rx>=0 && tx>=0);
    memset(&dst,0,sizeof dst);dst.ip[15]=1;dst.port=port;
    s->peer=dst;
    for(i=1;i<=2;i++){
        int64_t sent=i*400000;
        s->media_clock.sent=sent;
        s->media_clock.token=stamp_us(sent);
        put_ntp(frame+8,s->media_clock.token);
        put_ntp(frame+16,stamp_us(replay_unix_sec*1000000+sent+10001000));
        put_ntp(frame+24,stamp_us(replay_unix_sec*1000000+sent+10002000));
        VERIFY(!net_sendto(tx,frame,sizeof frame,&dst));
        VERIFY(net_recvfrom(rx,data,sizeof data,500,&from)==32);
        s->test_mono_us=sent+3000;
        VERIFY(!media_reply(s,&from,data,31));
        VERIFY(media_reply(s,&from,data,32)==(i==2));
        VERIFY(!media_reply(s,&from,data,32));
    }
    net_close(rx);net_close(tx);
    s->test_mono_us=1000000;
    VERIFY(media_time(s)==replay_unix_sec*1000000+11000000);
    puts("CP103 UDP ::1 NTP responses, rejected truncation and duplicates OK");
    return 0;
}
static int clock_test(struct buffered_clock *c)
{
    struct buffered_clock drift;
    int i;
    VERIFY(buffered_now(c,0)<0);
    c->sent=100000;c->token=1;
    VERIFY(!buffered_sample(c,2,stamp_us(10100000),stamp_us(10100100),101100));
    VERIFY(!buffered_sample(c,1,stamp_us(10100000),stamp_us(10100100),201100));
    c->sent=200000;c->token=3;
    VERIFY(!buffered_sample(c,3,stamp_us(10213000),stamp_us(10214000),221000));
    c->sent=900000;c->token=4;
    VERIFY(buffered_sample(c,4,stamp_us(10901000),stamp_us(10902000),903000));
    VERIFY(buffered_now(c,1000000)==11000000);
    drift=*c;
    for(i=1;i<=60;i++){
        int64_t tx=1000000LL+i*1000000LL;
        drift.sent=tx;drift.token=i;
        buffered_sample(&drift,i,stamp_us(tx+10001000+i*50),stamp_us(tx+10002000+i*50),tx+3000);
    }
    VERIFY(drift.offset>10002000 && drift.offset<=10003000);
    VERIFY(buffered_now(&drift,68000000)<0);
    puts("CP103 NTP token, RTT selection, 60s simulated +50ppm drift, timeout OK");
    return 0;
}
int airplay_replay_test(void)
{
    static struct session t;
    struct session *s=&t;
    struct bp *reply=NULL,*d;
    const struct bp *list,*st;
    unsigned count,port,i;
    uint64_t old_id;
    static int16_t block[940*8];
    g_opt.aux_source=0xf3;
    int fd;
    const unsigned long long id=0x100000005ULL;
    struct cp103 *p;
    g_cur=s;
    g_opt.width=1280;g_opt.height=480;g_opt.fps=30;g_opt.audio=1;
    s->test_mono_us=1000000;
    VERIFY(transact(s,"GET","/info",NULL,&reply)==200);
    list=bp_get(reply,"audioFormats");
    VERIFY(list && list->n && !bp_get(reply,"mainBufferedInfo"));
    count=list->n;
    VERIFY(transact(s,"SETUP","/",offer103(),&reply)==200);
    VERIFY(!s->buffered && (!bp_get(reply,"enabledFeatures") || !bp_get(reply,"enabledFeatures")->n));
    VERIFY(transact(s,"GET","/info",NULL,&reply)==200 && !bp_get(reply,"mainBufferedInfo"));
#ifdef CP103_AUTO_EQ
    g_opt.f3_51=1;
    VERIFY(transact(s,"SETUP","/",bp_dict(),&reply)==200);
    s->have_shared=1;
    VERIFY(transact(s,"SETUP","/",offer103(),&reply)==200);
    list=bp_get(reply,"enabledFeatures");
    VERIFY(list && list->n==1 && !strcmp(list->items[0]->s,"mainBuffered"));
    VERIFY(transact(s,"GET","/info",NULL,&reply)==200);
    list=bp_get(reply,"audioFormats");
    VERIFY(list && list->n==count+1 && bp_get(reply,"mainBufferedInfo"));
    st=bp_get(list->items[count],"audioOutputFormatsExtended");
    VERIFY(st && st->n==2 && st->items[0]->u==65 && st->items[1]->u==23);
    VERIFY(transact(s,"TEARDOWN","/",NULL,&reply)==200 && !s->buffered);
    s->have_shared=0;
    g_opt.f3_51=0;
#endif
    /* 0123 (USB1) carries the F32 six-channel route: it must negotiate CP103 as well. */
    g_opt.aux_source=0x123;
    VERIFY(transact(s,"SETUP","/",bp_dict(),&reply)==200);
    s->have_shared=1;
    VERIFY(transact(s,"SETUP","/",replay_stream(65,id),&reply)==400);
    VERIFY(transact(s,"SETUP","/",offer103(),&reply)==200);
    list=bp_get(reply,"enabledFeatures");
    VERIFY(list && list->n==1 && !strcmp(list->items[0]->s,"mainBuffered"));
    VERIFY(transact(s,"GET","/info",NULL,&reply)==200);
    list=bp_get(reply,"audioFormats");
    VERIFY(list && list->n==count+1 && bp_get(reply,"mainBufferedInfo"));
    puts("CP103 source 0123 (USB1) negotiated OK");
    VERIFY(transact(s,"TEARDOWN","/",NULL,&reply)==200 && !s->buffered);
    s->have_shared=0;
    /* 00FC remains the fallback and goes through the same negotiation. */
    g_opt.aux_source=0xfc;
    VERIFY(transact(s,"SETUP","/",bp_dict(),&reply)==200);
    s->have_shared=1;
    VERIFY(transact(s,"SETUP","/",replay_stream(65,id),&reply)==400);
    VERIFY(transact(s,"SETUP","/",offer103(),&reply)==200);
    list=bp_get(reply,"enabledFeatures");
    VERIFY(list && list->n==1 && !strcmp(list->items[0]->s,"mainBuffered"));
    VERIFY(transact(s,"GET","/info",NULL,&reply)==200);
    list=bp_get(reply,"audioFormats");
    VERIFY(list && list->n==count+1 && bp_get(reply,"mainBufferedInfo"));
    VERIFY(bp_num_or(list->items[0],"type",0)==100);
    st=list->items[count];
    VERIFY(bp_num_or(st,"type",0)==103 && bp_num_or(st,"audioOutputFormats",0)==0x400000);
    list=bp_get(st,"audioOutputFormatsExtended");
    VERIFY(list && list->n==2 && list->items[0]->u==65 && list->items[1]->u==23);
    puts("CP103 source F3 disabled, 00FC negotiated OK");
    puts("CP103 RTSP /info stereo preserved + negotiated 103 OK");
    s->have_shared=0;
    VERIFY(transact(s,"SETUP","/",replay_stream(65,id),&reply)==403);
    s->have_shared=1;
    VERIFY(transact(s,"SETUP","/",replay_stream(67,id),&reply)==400);
    VERIFY(transact(s,"SETUP","/",replay_stream(65,id),&reply)==200);
    list=bp_get(reply,"streams");
    VERIFY(list && list->n==1);
    st=list->items[0];
    port=(unsigned)bp_num_or(st,"dataPort",0);
    VERIFY(port && bp_num_or(st,"streamConnectionID",0)==id && bp_num_or(st,"audioBufferSize",0)==CP103_BYTES);
    VERIFY(!bp_get(st,"shk"));
    old_id=cp103_stream_id(s->buffered);
    VERIFY(old_id && bp_get(st,"streamID") && bp_get(st,"streamID")->u==old_id);
    p=cp103_player(s->buffered);
    VERIFY(p && transact(s,"SETUP","/",replay_stream(65,id),&reply)==400 && cp103_player(s->buffered)==p);
    fd=replay_send_apac((unsigned short)port);
    VERIFY(fd>=0);
    VERIFY(wait_audio(s->buffered,1,0));
    VERIFY(!replay_more_apac(fd));
    VERIFY(wait_audio(s->buffered,6,0));
    {struct buffered_clock sim={0};VERIFY(clock_test(&sim)==0);}
    VERIFY(transact(s,"GETANCHOR","/",NULL,&reply)==400);
    VERIFY(replay_voice(0));
    VERIFY(replay_a2i_before_anchor());
    VERIFY(timing_loop(s)==0);
    d=bp_dict();
    bp_set(d,"rate",bp_real(1));bp_set(d,"mediaTimeScale",bp_int(1000000000));
    bp_set(d,"mediaTimeValue",bp_int(0));bp_set(d,"networkTimeSecs",bp_int(replay_unix_sec+11));
    bp_set(d,"networkTimeFrac",bp_uint(0));
    VERIFY(transact(s,"SETRATEANCHORTIME","/",d,&reply)==200);
    VERIFY(wait_audio(s->buffered,6,4));
    for(i=0;i<23;i++){
        /* Ten buffers are primed at the same time, then notifications arrive. */
        s->test_mono_us=1000000+(i<10?0:(i-9)*256000000LL/44100);
        VERIFY(wait_audio(s->buffered,6,i>=8?6:i>=4?5:4));
        VERIFY(replay_a2i_block(i));
    }
    puts("CP103 background TCP 6 APAC packets -> fill_multi -> A2I OK");
    puts("CP103 Unix anchor and 1 GHz media scale render exact PCM");
    unsigned impulses=6;
#ifdef CP103_AUTO_EQ
    impulses=24;
#endif
    for(i=0;i<impulses;i++){
        g_opt.f3_51=i/6;
        VERIFY(transact(s,"FLUSHBUFFERED","/",bp_dict(),&reply)==200);
        replay_inject_channel(s->buffered,i%6);
        s->test_mono_us=1100000+i*30000;
        d=bp_dict();
        bp_set(d,"rate",bp_real(1));bp_set(d,"mediaTimeScale",bp_int(48000));
        bp_set(d,"mediaTimeValue",bp_int(0));bp_set(d,"networkTimeSecs",bp_int(replay_unix_sec+11));
        bp_set(d,"networkTimeFrac",bp_uint(((s->test_mono_us-1000000)*4294967296LL/1000000)<<32));
        VERIFY(transact(s,"SETRATEANCHORTIME","/",d,&reply)==200);
        VERIFY(replay_a2i_impulse(i%6));
    }
#ifdef CP103_AUTO_EQ
    puts("CP103 F3 opt-in negotiated and isolated PCM 6/6 OK");
    puts("CP103 F3 slots 2-7 identical to 00FC, monitor muted 6/6 OK");
    puts("CP103 F3 wide init PCM matched 00FC 6/6 OK");
    g_opt.f3_51=0;
    g_opt.aux_source=0xfc;
#endif
    puts("CP103 A2I isolated PCM 6/6 C,L,R,Ls,Rs,LFE -> 4,2,3,5,6,7 OK");
    VERIFY(transact(s,"POST","/command",speech_event(1),&reply)==200 && replay_voice(1));
    VERIFY(transact(s,"POST","/command",speech_event(0),&reply)==200 && replay_voice(2));
    VERIFY(transact(s,"POST","/command",speech_event(2),&reply)==200 && replay_voice(1));
    VERIFY(transact(s,"POST","/command",speech_event(-1),&reply)==200 && replay_voice(2));
    VERIFY(replay_voice(3) && replay_voice(4) && replay_voice(5) && replay_voice(6));
    puts("CP103 Siri, navigation, voice, call mute and recovery OK");
    VERIFY(transact(s,"GETANCHOR","/",NULL,&reply)==200 && bp_num_or(reply,"mediaTimeScale",0)==48000);
    VERIFY(transact(s,"FLUSHBUFFERED","/",bp_dict(),&reply)==200);
    puts("CP103 RTSP SETUP -> TCP APAC -> anchor -> decode OK");
    s->audio[0]=s->audio[1]=1;
    VERIFY(transact(s,"TEARDOWN","/",end103(id+1),&reply)==200 && cp103_player(s->buffered)==p);
    VERIFY(transact(s,"TEARDOWN","/",end103(id),&reply)==200 && !cp103_player(s->buffered));
    net_close(fd);
    VERIFY(s->audio[0] && s->audio[1]);
    VERIFY(replay_voice(0) && replay_a2i_profiles() && replay_voice(6));
    g_opt.aux_source=0xfc;
    VERIFY(transact(s,"SETUP","/",replay_stream(23,id+1),&reply)==200);
    VERIFY(cp103_stream_id(s->buffered) && cp103_stream_id(s->buffered)!=old_id);
    list=bp_get(reply,"streams");
    VERIFY(list && list->n==1);
    port=(unsigned)bp_num_or(list->items[0],"dataPort",0);
    {
        struct net_addr dest;
        unsigned active=0,packets,decoded;
        memset(&dest,0,sizeof dest);dest.ip[15]=1;dest.port=(unsigned short)port;
        fd=net_tcp_connect(&dest,2000); VERIFY(fd>=0);
        s->test_mono_us=2000000;
        d=bp_dict();
        bp_set(d,"rate",bp_real(1));bp_set(d,"mediaTimeScale",bp_int(48000));
        bp_set(d,"mediaTimeValue",bp_int(0));bp_set(d,"networkTimeSecs",bp_int(replay_unix_sec+12));
        bp_set(d,"networkTimeFrac",bp_uint(0));
        VERIFY(transact(s,"SETRATEANCHORTIME","/",d,&reply)==200);
        for(i=0;i<64;i+=4){
            unsigned k;
            VERIFY(!replay_aac_batch(fd,i));
            VERIFY(wait_audio(s->buffered,i+4,i+4));
            for(k=0;k<4;k++){
                int speech=0,got;
                unsigned j;
                s->test_mono_us=2000000+((i+k)*1024LL*1000000+24000)/48000;
                if(i+k==63){
                    VERIFY(replay_a2i_aac());
                    continue;
                }
                unsigned fmt=0;
                got=airplay_buffered_output(block,940,&speech,&fmt);
                VERIFY(got<=0 || fmt==23);
                /* FAAD's priming packet can leave realtime audio selected. */
                VERIFY(got>=0 || (i+k==0 && got==-1));
                if(got>930)active++;
                for(j=0;j<940*8;j++) if(j%8!=2 && j%8!=3) VERIFY(!block[j]);
            }
        }
        net_close(fd);
        for(i=0;i<500 && cp103_status(s->buffered,&packets,&decoded)!=CP103_EOF;i++) sleep_ms(3);
        VERIFY(i<500 && active>=62 && packets==64 && decoded==64);
        puts("CP103 background AAC 64 packets, stereo isolation, EOF OK");
    }
    d=end103(id+1);
    bp_set(bp_get(d,"streams")->items[0],"streamID",bp_uint(old_id));
    VERIFY(transact(s,"TEARDOWN","/",d,&reply)==200 && cp103_player(s->buffered));
    d=bp_dict();bp_set(d,"streamID",bp_uint(old_id));
    VERIFY(transact(s,"FLUSHBUFFERED","/",d,&reply)==400);
    d=bp_dict();bp_set(d,"streams",bp_int(103));
    VERIFY(transact(s,"TEARDOWN","/",d,&reply)==400 && cp103_player(s->buffered));
    g_cur=NULL;
    VERIFY(transact(s,"TEARDOWN","/",NULL,&reply)==200 && cp103_player(s->buffered));
    g_cur=s;
    puts("CP103 RTSP stale IDs, malformed teardown, inactive session OK");
    VERIFY(transact(s,"TEARDOWN","/",NULL,&reply)==200 && !s->buffered && !s->audio[0]);
    VERIFY(transact(s,"GET","/info",NULL,&reply)==200 && !bp_get(reply,"mainBufferedInfo"));
    bp_free(reply);g_cur=NULL;
    puts("CP103 RTSP selective TEARDOWN, reopen AAC, full reset OK");
    return 0;
}
#undef VERIFY
