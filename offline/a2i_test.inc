/* Run the real output pump against an in-memory A2I function table. */
static struct {
    struct a2i_config config;
    short buf[2048];
    unsigned writes,starts,opens,notifications,closed;
    int bad,fail_start,fail_write,short_buffer,reject11,expect_stereo;
    uint32_t flags;
} mock;
static int mock_open(void **h,const struct a2i_config *c)
{
    mock.opens++;
    if(mock.reject11 && c->buffers==11)return -1;
    mock.config=*c;
    *h=&mock;
    return 0;
}
static int mock_close(void **h){mock.closed++;*h=NULL;return 0;}
static int mock_start(void *h)
{
    mock.starts++;
    if(h!=&mock || mock.writes!=2 || mock.starts!=1) mock.bad=1;
    return mock.fail_start?-1:0;
}
static int mock_notify(void *h){mock.notifications++;return h!=&mock;}
static int mock_buffer(void *h,void **p,size_t *n)
{
    *p=mock.buf;*n=sizeof mock.buf-(mock.short_buffer?1:0);
    memset(mock.buf,0x55,sizeof mock.buf);
    return h!=&mock;
}
static int mock_write(void *h,const void *ptr,size_t n,uint32_t flags)
{
    const uint32_t want = mock.expect_stereo ? 0xb0100800u : mock.config.cookie==0x0abababa ? 0xb0c00800u :
                          (mock.writes==0 ? 0xb0100800u : 0);
    if(h!=&mock || ptr!=mock.buf || n!=4096 ||
       flags!=want) mock.bad=1;
    if(mock.fail_write)return -1;
    mock.writes++;
    mock.flags=flags;
    return 0;
}
static int mock_begin(unsigned src,int reject11)
{
    memset(&mock,0,sizeof mock);
    mock.reject11=reject11;
    g_opt.aux_source=src;
    g_rate=44100;
    g_a2i.open=mock_open;g_a2i.close=mock_close;g_a2i.start=mock_start;
    g_a2i.notification=mock_notify;g_a2i.buffer=mock_buffer;g_a2i.write=mock_write;
    strcpy(g_main.endpoint,"input_multich_0");
    if(out_open(&g_main))return 0;
    return mock.config.magic==0x02000000 && mock.config.direction==0 &&
           mock.config.buffers==(reject11?3:11) && mock.config.channels==8 &&
           mock.config.buffer_bytes==4096 && mock.config.interleaved==1 &&
           mock.config.bytes_per_sample==2 && mock.config.rate==44100;
}
#define A2CHECK(x) do{if(!(x)){printf("CP103 FAIL A2I line %d: %s\n",__LINE__,#x);return 0;}}while(0)
static int mock_pump(void)
{
    /* Simulate the notification cadence without a physical clock. */
    g_main.last_write=0;
    return pump(&g_main,fill_multi);
}
int replay_a2i_before_anchor(void)
{
    unsigned i;
    A2CHECK(mock_begin(0x123,0));
    memset(&g_rs,0,sizeof g_rs);
    for(i=0;i<256;i++)q_push(&g_q[Q_MEDIA],1200,-600);
    A2CHECK(mock_pump()==1 && !mock.bad);
    const short *last=mock.buf+255*8;
    A2CHECK(last[0]==1200 && last[1]==-600);
    A2CHECK(last[2]==1200 && last[3]==-600);
    out_close(&g_main);
    puts("CP103 realtime stereo until buffered PCM OK");
    return 1;
}
extern short reference_lr[5644][2];
int replay_a2i_block(unsigned k)
{
    unsigned i,j;
#ifdef CP103_AUTO_EQ
    static struct fc_apac_live *controller;
    if(!k) {
        A2CHECK(mock_begin(0xfc,0));
        fc_output=fc_apac_map(1);
        controller=fc_apac_map(0);
        A2CHECK(fc_output && controller && !controller->last);
    }
    A2CHECK(mock_pump()==1 && !mock.bad);
    if(k<2) A2CHECK(!controller->last);
    if(k==2) A2CHECK(fc_apac_fresh((uint32_t)ms_now(),controller->last));
#else
    static struct fc_live *controller;
    if(!k) {
        A2CHECK(mock_begin(0xfc,0));
        fc_output=fc_map(1);
        controller=fc_map(0);
        A2CHECK(fc_output && controller && controller->pid==(unsigned)getpid());
        A2CHECK(!atomic_set_value((volatile unsigned *)&controller->busy,1));
        A2CHECK(atomic_set_value((volatile unsigned *)&fc_output->busy,1)==1);
    }
    mock.expect_stereo=k==3;
    if(k==3) controller->stereo_until=fc_now()+200;
    if(k==4) controller->stereo_until=0;
    A2CHECK(mock_pump()==1 && !mock.bad);
    if(k==2) A2CHECK(controller->format==65 && controller->blocks==1);
    if(k==4) A2CHECK(controller->stereo_writes==1 && controller->return_writes==1);
#endif
    A2CHECK(mock.starts==(k>=1));
    for(i=0;i<256;i++){
        unsigned ix=k*256+i;
        short *o=mock.buf+8*i;
        int left=ix<5644?reference_lr[ix][0]:0;
        int right=ix<5644?reference_lr[ix][1]:0;
        if(o[2]!=left || o[3]!=right){
            printf("CP103 FAIL A2I frame %u got %d,%d expected %d,%d\n",ix,o[2],o[3],left,right);
            return 0;
        }
        A2CHECK(o[0]==(int)(0.4*left) && o[1]==(int)(0.4*right));
        for(j=4;j<8;j++) A2CHECK(!o[j]);
    }
    if(k==22){
        A2CHECK(mock.writes==23 && mock.notifications==13);
        out_close(&g_main);
#ifdef CP103_AUTO_EQ
        A2CHECK(!controller->last);
        munmap(controller,sizeof *controller);
        fc_apac_close();
        puts("CP103 FC143 APAC monitor and close OK");
#else
        A2CHECK(controller->generation==1 && controller->format==0);
        munmap(controller,sizeof *controller);
        munmap(fc_output,sizeof *fc_output);
        fc_output=NULL;
        shm_unlink(FC_SHM);
        puts("CP103 FC141 mapped APAC output, A2I flags and close OK");
#endif
        A2CHECK(mock.closed==1);
        puts("CP103 A2I 23 x 4096 B, 5644 PCM frames exact, zero tail OK");
    }
    return 1;
}
int replay_a2i_impulse(unsigned channel)
{
    static const unsigned expected[6]={4,2,3,5,6,7};
    unsigned k,i,j,peak=0;
    A2CHECK(mock_begin(g_opt.f3_51 ? 0xf3 : 0xfc,0));
    A2CHECK(mock.config.cookie==0x0abababa);
    for(k=0;k<4;k++){
        A2CHECK(mock_pump()==1 && !mock.bad);
        for(i=0;i<256;i++){
            short *o=mock.buf+8*i;
            for(j=2;j<8;j++){
                if(j!=expected[channel]) A2CHECK(o[j]==0);
                else if(o[j]>0 && (unsigned)o[j]>peak) peak=o[j];
            }
            if(channel==5) A2CHECK(!o[0] && !o[1]);
        }
    }
    out_close(&g_main);
    A2CHECK(peak>5000 && mock.starts==1);
    return 1;
}
int replay_a2i_profiles(void)
{
    static const unsigned ids[]={0x123,0x122,0xfc,0x27,0xf3};
    unsigned k,i;
    for(k=0;k<5;k++){
        int factory=k<4;
        A2CHECK(mock_begin(ids[k],0));
        A2CHECK(mock.config.cookie==(factory?0x0abababa:0x05555555));
        memset(&g_rs,0,sizeof g_rs);
        for(i=0;i<768;i++)q_push(&g_q[Q_MEDIA],1200,-600);
        A2CHECK(mock_pump()==1 && !mock.starts);
        A2CHECK(mock_pump()==1 && mock.starts==(unsigned)factory);
        A2CHECK(mock_pump()==1 && !mock.bad);
        A2CHECK(mock.buf[0]==1200 && mock.buf[1]==-600);
        A2CHECK(mock.buf[2]==1200 && mock.buf[3]==-600);
        for(i=4;i<8;i++)A2CHECK(mock.buf[i]==0);
        out_close(&g_main);
    }
    A2CHECK(mock_begin(0x123,1) && mock.opens==2);
    mock.short_buffer=1;
    A2CHECK(mock_pump()<0 && !mock.writes);
    out_close(&g_main);
    A2CHECK(mock_begin(0x123,0));
    mock.fail_write=1;
    A2CHECK(!mock_pump() && !mock.writes && !mock.starts);
    mock.fail_write=0;
    A2CHECK(mock_pump()==1 && !mock.starts);
    mock.fail_start=1;
    A2CHECK(mock_pump()<0 && mock.starts==1 && mock.writes==2);
    out_close(&g_main);
    A2CHECK(mock_begin(0x123,0) && !g_main.primed);
    A2CHECK(mock_pump()==1 && mock_pump()==1 && mock.starts==1 && !mock.bad);
    out_close(&g_main);
    puts("CP103 A2I 0123/0122/00FC/0027 stereo, F3 legacy, fallback and faults OK");
    return 1;
}
int replay_a2i_aac(void)
{
    unsigned i,j,seen=0;
    A2CHECK(mock_begin(0xfc,0));
    for(i=0;i<3;i++){
        A2CHECK(mock_pump()==1 && !mock.bad);
        for(j=0;j<256;j++){
            short *o=mock.buf+8*j;
            A2CHECK(!o[4] && !o[5] && !o[6] && !o[7]);
            if(o[2] && o[3])seen++;
        }
    }
    A2CHECK(mock.starts==1 && seen>500);
    out_close(&g_main);
    puts("CP103 A2I AAC reopen 768 frames, slots 4-7 silent OK");
    return 1;
}
#undef A2CHECK
