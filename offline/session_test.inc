/* Runs in the offline QNX binary with only lwIP's internal ::1 interface. */
static const uint8_t testkey[32]={9,8,7};
static struct bp *stream_desc(int format)
{
    struct bp *d=bp_dict();
    bp_set(d,"type",bp_int(103));
    bp_set(d,"audioType",bp_str("media"));
    bp_set(d,"packetFormatAPAP",bp_bool(1));
    bp_set(d,"audioFormatIndex",bp_int(format));
    bp_set(d,"audioFormat",bp_int(format==23?0x800000:0));
    bp_set(d,"spf",bp_int(1024));
    bp_set(d,"shk",bp_data(testkey,32));
    return d;
}
static size_t envelope(unsigned id,unsigned format,const uint8_t *au,size_t bytes)
{
    size_t i=0;
    uint8_t *h=wire+4,*ct=h+15;
    crypto_aead_ctx ctx;
    memset(wire,0,sizeof wire);
    plain[i++]=2;plain[i++]=1;plain[i++]=(uint8_t)format;
    plain[i++]=8;plain[i++]=2;plain[i++]=4;plain[i++]=0;
    if(format==65){
        plain[i++]=18;plain[i++]=33;memcpy(plain+i,blob+24,33);i+=33;
    }
    plain[i++]=0;
    memcpy(plain+i,au,bytes);i+=bytes;
    if(format==65){
        const uint64_t pts=(uint64_t)id*1024*1000000000/48000;
        const uint32_t scale=1000000000;
        unsigned j;
        for(j=0;j<8;j++)h[j]=(uint8_t)(pts>>(56-8*j));
        for(j=0;j<4;j++)h[8+j]=(uint8_t)(scale>>(24-8*j));
    }else{
        h[5]=(uint8_t)(id>>6);h[6]=(uint8_t)(id<<2);
        h[10]=0xbb;h[11]=0x80;
    }
    h[14]=(uint8_t)id;
    ct[i+16]=(uint8_t)(id+1);
    crypto_aead_init_djb(&ctx,testkey,ct+i+16);
    crypto_aead_write(&ctx,ct,ct+i,h,12,plain,i);
    i+=43;
    wire[2]=(uint8_t)(i>>8);wire[3]=(uint8_t)i;
    return i;
}
static int command(struct cp103 *p,const char *op,struct bp *req,int64_t now)
{
    unsigned n;
    unsigned char *b=bp_encode(req,&n);
    struct bp *parsed=bp_decode(b,n),*ans=bp_dict();
    int rc=cp103_control(p,op,parsed,ans,now);
    bp_free(req);bp_free(parsed);bp_free(ans);free(b);
    return rc;
}
static struct bp *rate(int x)
{
    struct bp *d=bp_dict();
    bp_set(d,"rate",bp_real(x));
    return d;
}
static struct bp *anchor(unsigned pts,unsigned scale)
{
    struct bp *d=rate(1);
    bp_set(d,"mediaTimeValue",bp_int(pts));
    bp_set(d,"mediaTimeScale",bp_int(scale));
    bp_set(d,"networkTimeSecs",bp_int(11));
    bp_set(d,"networkTimeFrac",bp_uint(1ULL<<63));
    bp_set(d,"networkTimeTimelineID",bp_uint(1234));
    bp_set(d,"networkTimeFlags",bp_int(0));
    return d;
}
static int session_test(void)
{
    struct cp103_session *s=cp103_session_new();
    struct bp *req=bp_dict(),*answer=bp_dict(),*info=bp_dict(),*st=stream_desc(23),*result=bp_dict();
    const struct bp *list,*indices;
    struct cp103 *p;
    struct net_addr dest;
    unsigned i,j,port;
    int fd,rc;
    size_t n;
    const uint8_t *au[]={tone0,tone1,tone2,tone3};
    const size_t size[]={sizeof tone0,sizeof tone1,sizeof tone2,sizeof tone3};
    CHECK(s && cp103_negotiate(s,req,answer)==0 && !cp103_info(s,info));
    CHECK(!bp_get(info,"mainBufferedInfo") && cp103_listen(s,st,slots,result)<0);
    bp_add(bp_set(req,"features",bp_array()),bp_str("mainBuffered"));
    bp_add(bp_set(answer,"enabledFeatures",bp_array()),bp_str("altScreen"));
    CHECK(cp103_negotiate(s,req,answer)==1 && cp103_info(s,info)==1);
    list=bp_get(answer,"enabledFeatures");
    CHECK(list && list->n==2 && !strcmp(list->items[1]->s,"mainBuffered"));
    list=bp_get(info,"audioFormats");
    CHECK(bp_get(info,"mainBufferedInfo") && list && list->n==1);
    {
        const struct bp *mbi=bp_get(info,"mainBufferedInfo");
        const struct bp *dcx=mbi?bp_get(mbi,"DCXEnabled"):NULL;
        CHECK(dcx && dcx->type==BP_BOOL && dcx->u==1);
        puts("CP103 mainBufferedInfo DCXEnabled=1 OK");
    }
    indices=bp_get(list->items[0],"audioOutputFormatsExtended");
    CHECK(indices && indices->n==2 && indices->items[0]->u==65 && indices->items[1]->u==23);
    puts("CP103 negotiated 65/23 (6ch, no 5.1.2 offer); starting isolated lwIP");
    CHECK(!net_init());
    CHECK(cp103_listen(s,st,slots,result)==0);
    { extern int cp103_test_contention(struct cp103_session *); CHECK(!cp103_test_contention(s)); }
    puts("CP103 render while producer lock held OK");
    { extern int cp103_test_concurrent_flush(struct cp103_session *); CHECK(!cp103_test_concurrent_flush(s)); }
    puts("CP103 concurrent producer render flush OK");
    port=(unsigned)bp_num_or(result,"dataPort",0);
    CHECK(port && bp_num_or(result,"audioBufferSize",0)==CP103_BYTES);
    p=cp103_player(s);
    memset(&dest,0,sizeof dest);dest.ip[15]=1;dest.port=(unsigned short)port;
    fd=net_tcp_connect(&dest,2000);CHECK(fd>=0);
    puts("CP103 TCP connected");
    for(i=0;i<9;i++){
        unsigned k=i%5;
        n=k==4?envelope(i,65,blob+81,rd(blob+57)):envelope(i,23,au[k],size[k]);
        if(!i){
            CHECK(!net_send(fd,wire,2));
            CHECK(cp103_receive(s,1000)==CP103_MORE && cp103_partial(p));
            CHECK(!net_send(fd,wire+2,(int)n-2));
        }else CHECK(!net_send(fd,wire,(int)n));
    }
    for(j=0;j<40 && cp103_pending(p)<9;j++){
        rc=cp103_receive(s,500);
        CHECK(rc==CP103_MORE || rc==CP103_FRAME);
    }
    CHECK(cp103_pending(p)==9 && cp103_decode_next(p)==CP103_MORE);
    CHECK(!command(p,"GETANCHOR",rate(1),10000000));
    CHECK(command(p,"SETRATEANCHORTIME",anchor(0,0),10000000)<0);
    CHECK(!command(p,"SETRATEANCHORTIME",anchor(0,48000),10000000));
    CHECK(cp103_render(p,11000000,pcm[0],256)==0);
    memset(peaks,0,sizeof peaks);
    total=0;
    for(i=0;i<9;i++){
        rc=cp103_decode_next(p);
        if(rc!=CP103_FRAME)printf("CP103 decode %u rc %d\n",i,rc);
        CHECK(rc==CP103_FRAME);
        if(i==1){
            CHECK(!command(p,"SETRATE",rate(0),11521333));
            CHECK(cp103_render(p,11521333,pcm[0],256)==0 && cp103_decode_next(p)==CP103_MORE);
            CHECK(!command(p,"SETRATEANCHORTIME",anchor(0,48000),11521333));
            CHECK(cp103_render(p,11521333,pcm[0],256)==256);
        }
        while(drain(p)){}
        if(i==3 || i==8){
            CHECK(peaks[6]>100 && peaks[2]>100);
            for(j=0;j<8;j++) if(j!=6 && j!=2) CHECK(!peaks[j]);
            printf("CP103 AAC L=%u R=%u\n",peaks[6],peaks[2]);
            memset(peaks,0,sizeof peaks);
        }else if(i==4){
            CHECK(peaks[2] && peaks[6]);
            memset(peaks,0,sizeof peaks);
        }
    }
    CHECK(cp103_switches(p)==2 && !cp103_pending(p));
    puts("CP103 TCP AAC -> APAC -> AAC; anchor/pause/resume OK");
    for(i=9;i<12;i++){
        n=envelope(i,23,tone1,sizeof tone1);
        CHECK(!net_send(fd,wire,(int)n));
    }
    for(j=0;j<15 && cp103_pending(p)<3;j++) CHECK(cp103_receive(s,500)>=0);
    CHECK(cp103_pending(p)==3);
    {
        struct bp *d=bp_dict();
        bp_set(d,"flushFromSeq",bp_int(9));bp_set(d,"flushUntilSeq",bp_int(10));
        CHECK(!command(p,"FLUSHBUFFERED",d,12000000));
        CHECK(cp103_pending(p)==1);
        CHECK(!command(p,"FLUSHBUFFERED",bp_dict(),12000000));
        CHECK(!cp103_pending(p));
    }
    net_close(fd);
    CHECK(cp103_receive(s,1500)==CP103_EOF);
    cp103_session_free(s);
    bp_free(req);bp_free(answer);bp_free(info);bp_free(st);bp_free(result);
    puts("CP103 range flush, full flush, EOF OK");
    return 0;
}

struct bp *replay_stream(unsigned fmt, unsigned long long id)
{
    struct bp *d=bp_dict(), *st=stream_desc(fmt);
    bp_set(st,"streamConnectionID",bp_uint(id));
    bp_add(bp_set(d,"streams",bp_array()),st);
    return d;
}
int replay_send_apac(unsigned short port)
{
    struct net_addr dest;
    size_t n=envelope(0,65,blob+81,rd(blob+57));
    int fd;
    memset(&dest,0,sizeof dest);dest.ip[15]=1;dest.port=port;
    fd=net_tcp_connect(&dest,2000);
    if(fd<0) return -1;
    if(net_send(fd,wire,(int)n)){net_close(fd);return -1;}
    return fd;
}
int replay_more_apac(int fd)
{
    size_t off=81+rd(blob+57);
    unsigned i;
    for(i=1;i<6;i++){
        size_t bytes=rd(blob+57+4*i);
        size_t n=envelope(i,65,blob+off,bytes);
        if(net_send(fd,wire,(int)n)) return -1;
        off+=bytes;
    }
    return 0;
}
int replay_aac_batch(int fd,unsigned first)
{
    const uint8_t *au[]={tone0,tone1,tone2,tone3};
    const size_t size[]={sizeof tone0,sizeof tone1,sizeof tone2,sizeof tone3};
    unsigned i;
    for(i=0;i<4;i++){
        size_t n=envelope(first+i,23,au[i],size[i]);
        if(net_send(fd,wire,(int)n)) return -1;
    }
    return 0;
}
