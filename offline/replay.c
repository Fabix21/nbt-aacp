/* Synthetic authenticated APAP envelopes around the reference APAC frames.
 * Only for tests. The dummy key and slot layout never reach a vehicle. */
#include "cp103.h"
#ifdef CP103_EMBEDDED
#include "cp.h"
#include "tones.h"
#endif
#include "cp_bplist.h"
#include <stdlib.h>
#include "apac_bridge.h"
#include "monocypher.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>
#define CHECK(x) do { if(!(x)){printf("CP103 FAIL line %d: %s\n",__LINE__,#x);return 1;} }while(0)
static const uint8_t key[32]={1,2,3}, slots[6]={6,2,0,4,1,7};
static uint8_t blob[149262], wire[8192], plain[4096];
static int16_t pcm[256][8];
static unsigned peaks[8];
static size_t total;
static uint32_t rd(const uint8_t *p){uint32_t x;memcpy(&x,p,4);return x;}
static size_t frame(int id,const uint8_t *data,size_t n)
{
    size_t i=0;
    uint8_t *h=wire+4,*ct=h+15;
    crypto_aead_ctx ctx;
    memset(wire,0,sizeof wire);
    if(!id){
        const uint8_t tlv[]={2,1,65,8,2,4,0,18,33};
        memcpy(plain,tlv,sizeof tlv);i+=sizeof tlv;
        memcpy(plain+i,blob+24,33);i+=33;
    }
    plain[i++]=0;
    memcpy(plain+i,data,n);i+=n;
    h[6]=(uint8_t)(id*4);h[10]=0xbb;h[11]=0x80;h[14]=(uint8_t)id;
    ct[i+16]=(uint8_t)(id+1);
    crypto_aead_init_djb(&ctx,key,ct+i+16);
    crypto_aead_write(&ctx,ct,ct+i,h,12,plain,i);
    i+=43;
    wire[2]=(uint8_t)(i>>8);wire[3]=(uint8_t)i;
    return i;
}
short reference_lr[5644][2];
static int capture_lr=1;
static size_t drain(struct cp103 *s){
    size_t n=cp103_pull(s,pcm[0],256),i;
    if(capture_lr && total+n<=5644)
        for(i=0;i<n;i++){reference_lr[total+i][0]=pcm[i][6];reference_lr[total+i][1]=pcm[i][2];}
    total+=n;
    for(i=0;i<n*8;i++){
        int v=pcm[i/8][i%8];
        unsigned a=(unsigned)(v<0?-v:v);
        if(a>peaks[i%8]) peaks[i%8]=a;
    }
    return n;
}
#ifdef CP103_EMBEDDED
#include "session_test.inc"
#endif
int cp103_replay(const char *file)
{
    FILE *f=fopen(file,"rb");
    spa_apac_decoder_t *dec=NULL;
    spa_apac_stream_info_t info;
    struct cp103 *s;
    uint32_t ch,len,rate;
    size_t i,j,n,used,at=81,ref=81,k,full=0;
    unsigned epoch=1;
    double worst=0,peak=0;
    int rc;
    CHECK(f && fread(blob,1,sizeof blob,f)==sizeof blob-1);
    fclose(f);
    CHECK(!memcmp(blob,"APACFRM1",8) && rd(blob+8)==6 && rd(blob+12)==6 && rd(blob+16)==1024 && rd(blob+20)==33);
    for(i=0;i<6;i++){
        n=rd(blob+57+i*4);CHECK(n && n<4000);ref+=n;
    }
    CHECK(ref+6*6144*4==sizeof blob-1);
    CHECK(!spa_apac_create(blob+24,33,&dec,&ch,&len,&rate));
    CHECK(!spa_apac_get_info(dec,&info));
    printf("CP103 layout=%08x remap=%u rate=%u ch=%u frames=%u\n",(unsigned)info.channelLayoutTag,info.hasRemap,(unsigned)rate,(unsigned)ch,(unsigned)len);
    spa_apac_destroy(dec);
    CHECK(!cp103_open(102,65,key,slots));
    {
        struct cp103 *p66=cp103_open(103,66,key,slots);
        CHECK(p66);
        if(p66) cp103_close(p66);
    }
    {
        static const float in[8]={1,2,3,4,5,6,7,8};
        static const float want[6]={3,1,2,8.5f,10,2};
        struct cp103 *p66=cp103_open(103,66,key,slots);
        int k;
        CHECK(p66);
        if(p66){
            cp103_test_fold(p66,in,1);
            for(k=0;k<6;k++) CHECK(fabsf(cp103_last_pcm(p66)[k]-want[k])<1e-6f);
            cp103_close(p66);
        }
        puts("CP103 5.1.2 fold L,R,C,LFE,Ls,Rs,TFL,TFR -> 5.1 OK");
    }
    {
        struct bp *offer=bp_dict(), *parsed;
        unsigned size=0;
        unsigned char *encoded;
        bp_set(offer,"type",bp_int(103));
        bp_set(offer,"audioType",bp_str("media"));
        bp_set(offer,"packetFormatAPAP",bp_bool(1));
        bp_set(offer,"audioFormatIndex",bp_int(65));
        bp_set(offer,"audioFormat",bp_int(0));
        bp_set(offer,"spf",bp_int(1024));
        CHECK(!cp103_setup(offer,slots));
        bp_set(offer,"shk",bp_data(key,32));
        encoded=bp_encode(offer,&size);CHECK(encoded);
        parsed=bp_decode(encoded,size);CHECK(parsed);
        s=cp103_setup(parsed,slots);CHECK(s);
        bp_free(parsed);bp_free(offer);free(encoded);
    }
    {
        struct bp *offer=bp_dict();
        struct cp103 *p66;
        bp_set(offer,"type",bp_int(103));
        bp_set(offer,"audioType",bp_str("media"));
        bp_set(offer,"packetFormatAPAP",bp_bool(1));
        bp_set(offer,"audioFormatIndex",bp_int(66));
        bp_set(offer,"audioFormat",bp_int(0));
        bp_set(offer,"spf",bp_int(1024));
        bp_set(offer,"shk",bp_data(key,32));
        p66=cp103_setup(offer,slots);
        CHECK(p66);
        if(p66) cp103_close(p66);
        bp_free(offer);
    }
    {
        struct cp103 *p=cp103_open(103,66,key,slots);
        struct bp *d=bp_dict(), *a=bp_dict();
        CHECK(p);
        bp_set(d,"rate",bp_real(1));
        bp_set(d,"mediaTimeValue",bp_int(1000000000LL));
        bp_set(d,"mediaTimeScale",bp_int(1000000000LL));
        CHECK(!cp103_control(p,"SETRATE",d,a,1000000));
        CHECK(bp_num_or(a,"mediaTimeValue",-1)==48000 && bp_num_or(a,"mediaTimeScale",-1)==48000);
        bp_free(d); bp_free(a);
        if(p) cp103_close(p);
        puts("CP103 SETRATE media-time anchor OK");
    }
    {
        static float pulse[1024][6];
        struct cp103 *p=cp103_open(103,65,key,slots);
        struct bp *d=bp_dict(), *a=bp_dict();
        struct cp103_stats stats;
        CHECK(p);
        bp_set(d,"rate",bp_int(1));
        CHECK(!cp103_control(p,"SETRATE",d,a,1000000));
        cp103_test_pcm(p,pulse[0],1024);
        unsigned fmt=0;
        CHECK(cp103_render_output(p,1010000,pcm[0],256,&fmt)>0 && fmt==65);
        stats=cp103_stats(p);
        CHECK(stats.late>0 && stats.rendered>0 && stats.empty==0);
        CHECK(cp103_render_output(p,1100000,pcm[0],256,&fmt)==0 && fmt==0);
        stats=cp103_stats(p);
        CHECK(stats.empty==256 && stats.late>0 && stats.rendered>0);
        cp103_close(p);bp_free(d);bp_free(a);
        puts("CP103 diagnostic late/empty/rendered counters OK");
    }
    {
        static float pulse[1024][6];
        static int16_t samples[1024][8];
        struct cp103 *p=cp103_open(103,65,key,slots);
        CHECK(p);
        cp103_test_pcm(p,pulse[0],1);
        cp103_test_pcm(p,pulse[0],1024);
        CHECK(cp103_pull(p,samples[0],1024)==941);
        cp103_close(p);
        puts("CP103 staging maximum 941 frames OK");
    }
    for(i=0;i<6;i++){
        size_t bytes=rd(blob+57+i*4);
        n=frame((int)i,blob+at,bytes);at+=bytes;
        for(j=0;j<n;){
            size_t take=i==0?1:37;
            if(take>n-j)take=n-j;
            rc=cp103_feed(s,epoch,wire+j,take,&used);
            if(rc==CP103_FULL){CHECK(!used && drain(s)==256);full++;continue;}
            if(rc<0)printf("CP103 packet %u rc %d\n",(unsigned)i,rc);
            CHECK(used && used<=take);
            j+=used;
            CHECK(rc==(j==n?CP103_FRAME:CP103_MORE));
        }
        for(k=0;k<6144;k++){
            float expected;
            double diff;
            memcpy(&expected,blob+ref,4);ref+=4;
            diff=fabs(cp103_last_pcm(s)[k]-expected);
            CHECK(diff>=0);
            if(diff>worst)worst=diff;
            if(fabs(expected)>peak)peak=fabs(expected);
        }
    }
    while(drain(s)){}
    printf("CP103 packets=6 samples=36864 relerr=%.8g frames=%u full=%u peaks",worst/peak,(unsigned)total,(unsigned)full);
    for(k=0;k<8;k++)printf(" %u",peaks[k]);
    printf("\n");
    capture_lr=0;
    CHECK(full && total==5644 && peak>0 && worst<peak*5e-6);
    CHECK(peaks[3]==0 && peaks[5]==0);
    /* This reference window has energy only in L and R, independently
       confirmed from the six float planes in frames.bin. */
    CHECK(peaks[2] && peaks[6] && !peaks[0] && !peaks[1] && !peaks[4] && !peaks[7]);
    {
        static float test[1024][6];
        static const unsigned expected[6]={0,6,2,1,7,4};
        for(k=0;k<6;k++){
            epoch=cp103_flush(s);
            memset(test,0,sizeof test);
            memset(peaks,0,sizeof peaks);
            total=0;
            test[256][k]=0.5f;
            cp103_test_pcm(s,test[0],1024);
            while(drain(s)){}
            CHECK(total==940);
            for(j=0;j<8;j++) CHECK(j==expected[k]?peaks[j]>5000:peaks[j]==0);
        }
        puts("CP103 6/6 isolated impulses, inactive slots zero");
    }
    /* Regression: an authenticated extension whose only plaintext byte is
     * the TLV terminator arrives after flush in real 0128 car logs. */
    epoch=cp103_flush(s);
    n=frame(1,blob,0);
    CHECK(cp103_feed(s,epoch,wire,n,&used)==CP103_FRAME && used==n);
    CHECK(cp103_pull(s,pcm[0],256)==0);
    n=frame(0,blob+81,rd(blob+57));
    CHECK(cp103_feed(s,epoch,wire,n,&used)==CP103_FRAME && used==n);
    CHECK(cp103_pull(s,pcm[0],256)==256);
    puts("CP103 empty extension after flush, then APAC PCM OK");
    epoch=cp103_flush(s);
    n=frame(0,blob+81,rd(blob+57));
    CHECK(cp103_feed(s,epoch-1,wire,n,&used)==CP103_STALE && used==0);
    CHECK(cp103_feed(s,epoch,wire,n,&used)==CP103_FRAME);
    epoch=cp103_flush(s);CHECK(!drain(s));
    wire[24]^=1;
    CHECK(cp103_feed(s,epoch,wire,n,&used)==CP103_AUTH && !drain(s));
    epoch=cp103_flush(s);
    memset(wire,255,4);
    CHECK(cp103_feed(s,epoch,wire,4,&used)==CP103_WIRE);
    cp103_close(s);
#ifdef CP103_EMBEDDED
    extern int airplay_replay_test(void);
    CHECK(session_test()==0);
    CHECK(airplay_replay_test()==0);
    {
        /* Hypotheses, NOT a vehicle profile. APAC input C,L,R,Ls,Rs,LFE. */
        static const uint8_t maps[2][6]={{2,3,4,7,5,6},{2,3,4,5,6,7}};
        static const uint8_t expect[2][6]={{4,2,3,5,6,7},{4,2,3,6,7,5}};
        static float pulse[1024][6];
        unsigned m;
        for(m=0;m<2;m++){
            s=cp103_open(103,65,key,maps[m]);
            CHECK(s);
            for(k=0;k<6;k++){
                cp103_flush(s);
                memset(pulse,0,sizeof pulse);
                memset(peaks,0,sizeof peaks);
                pulse[256][k]=0.5f;
                cp103_test_pcm(s,pulse[0],1024);
                while(drain(s)){}
                for(j=0;j<8;j++) CHECK(j==expect[m][k]?peaks[j]>5000:peaks[j]==0);
            }
            cp103_close(s);
        }
        puts("CP103 BMW A/B 12/12 isolated impulses, slots 0/1 silent");
    }
#endif
    /* More than 1.4 million output samples, wrap the queue and verify
     * the 147/160 conversion ratio between flushes. No wall-time pass threshold. */
    {
        static float pulse[1024][6];
        struct timespec t0,t1;
        unsigned loop,frames=0;
        int timed=!clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t0);
        s=cp103_open(103,65,key,slots);
        CHECK(s);
        for(loop=0;loop<1600;loop++) {
            size_t got;
            pulse[0][loop%6]=0.5f;
            cp103_test_pcm(s,pulse[0],1024);
            while((got=cp103_pull(s,pcm[0],256))!=0) frames+=(unsigned)got;
            CHECK(frames==(loop+1)*1024u*147u/160u);
            if(loop%100==99) cp103_flush(s);
        }
        cp103_close(s);
        CHECK(frames==1505280u);
        if(timed && !clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t1))
            printf("CP103 FIR CPU us=%lld\n",((long long)(t1.tv_sec-t0.tv_sec)*1000000000LL+t1.tv_nsec-t0.tv_nsec)/1000);
        puts("CP103 FIR 1505280 frames, 16 flushes, no drift OK");
    }
    puts("CP103 PASS");
    return 0;
}
#ifndef CP103_EMBEDDED
int main(int argc,char **argv){return argc==2?cp103_replay(argv[1]):1;}
#endif
