// g++ -std=c++11 test_surround_stats_host.cpp -o /tmp/stats && /tmp/stats
#define CP103_OFFLINE
#include "surround_stats.hpp"
#include "../carplay/surround/channel_meter.h"
#include <assert.h>
#include <time.h>
int main() {
    struct fc_apac_live *wr=fc_apac_map(1);
    struct surround_eq_live *status=surround_eq_map(1);
    assert(wr && status);
    assert(surround_stats::json(1000)=="null");
    surround_meter m={};
    m.rendered=256;
    int16_t block[256*8]={};
    const int16_t slots[8]={100,101,-32768,-1,42,66,77,88};
    memcpy(block,slots,sizeof slots);
    m.mediaPeak=2345; m.navPeak=12345; m.pcm.gainQ12=4096; m.pcm.duckPct=25;
    surround_measure(&m,block,256,65);
    surround_block(&m,wr,1000,0xfc,65,256,0);
    surround_eq e={1000,0xfc,0x102,0x2045,1,1,2,1,0,0x2045,0x1046,2,1,2,590,2,1};
    surround_publish(&status->seq,&status->eq,&e,sizeof e);
    using surround_stats::json;
    std::string s=json(1050);
    assert(s.find("\"mediaPeak\":2345,\"navPeak\":12345,\"gainQ12\":4096,\"duckPct\":25")!=std::string::npos);
    assert(s.find("\"peak\":[32768,1,42,88,66,77]")!=std::string::npos);
    assert(s.find("\"monitor\":[100,101]")!=std::string::npos);
    assert(s.find("\"amp\":\"0102\"")!=std::string::npos);
    assert(s.find("\"queued\":1")!=std::string::npos);
    assert(s.find("\"bmwToAmp\":1")!=std::string::npos);
    assert(s.find("\"bmwKind\":2,\"bmwSrc\":1,\"bmwLayout\":2,\"bmwAgeMs\":590,\"txSrc\":2")!=std::string::npos);
    assert(s.find("\"hdd\":\"2045\",\"oe\":\"1046\"")!=std::string::npos);
    assert(json(2700)=="null");
    m.rendered=64;
    surround_measure(&m,block,256,1);
    surround_block(&m,wr,1100,0xfc,1,256,0);
    assert(json(1100).find("\"peak\":[0,0,0,0,0,0]")!=std::string::npos);
    assert(json(1100).find("\"monitor\":[0,0]")!=std::string::npos);
    assert(json(1100).find("\"partial\":1")!=std::string::npos);
    assert(json(1100).find("\"navPeak\":12345")!=std::string::npos);
    // Error counters survive a dropped block, monitor peaks do not.
    surround_block(&m,wr,1200,0xf3,65,256,1);
    assert(json(1200).find("\"errors\":1")!=std::string::npos);
    assert(json(1200).find("\"monitor\":[0,0]")!=std::string::npos);
    assert(json(1200).find("\"queued\":0")!=std::string::npos);
    assert(json(1200).find("\"bmwKind\":0")!=std::string::npos);
    ++wr->seq; ++status->seq;
    assert(json(1200)=="null");
    ++wr->seq; ++status->seq;
    m.rendered=256;
    m.isolated=1;
    block[0]=block[1]=0;
    surround_measure(&m,block,256,65);
    surround_block(&m,wr,1250,0xf3,65,256,0);
    assert(json(1250).find("\"monitor\":[0,0],\"isolated\":1")!=std::string::npos);
    assert(json(1250).find("\"navPeak\":0")!=std::string::npos);
    block[0]=123;
    surround_measure(&m,block,256,65);
    surround_block(&m,wr,1260,0xfc,65,256,0);
    assert(json(1260).find("\"monitor\":[123,0],\"isolated\":0")!=std::string::npos);
    m.isolated=0;
    const unsigned count=620157; // one hour of 256-frame output blocks at 44100
    clock_t start=clock();
    for(unsigned i=0;i<count;i++) {
        block[i%2048]=(int16_t)i;
        surround_measure(&m,block,256,65);
        surround_block(&m,wr,1300+i*6,0xfc,65,256,0);
    }
    assert(wr->pcm.blocks==count+4 && wr->pcm.errors==1);
    printf("Meter %u blocks, %.3f us/block on host\n",count,
           1000000.0*(clock()-start)/CLOCKS_PER_SEC/count);
    munmap(wr,sizeof *wr); munmap(status,sizeof *status);
    shm_unlink(FC_APAC_NAME); shm_unlink(EQ_STATUS_NAME);
}
