// g++ -Iref -pthread test_fc_auto_eq_host.cpp -o /tmp/fc143 && /tmp/fc143
#define FC143_TEST
#include "fc_auto_eq.hpp"
#include <assert.h>

using namespace fc143;
static const unsigned me=0x2068;
static const uint8_t reg[]={2,0,0,0, 3,1,2,0x22, 0x46,0x20,0x40,0x24};
static const uint8_t source[]={0,0,0,0xfc,0};
static void setup(Route& r) {
    r.registry(reg,sizeof reg);
    View v={0,2,0,me,0x100e,3,0,0xc03,kOpStatus,0,source,5,50};
    r.receive(v,kNormal);
    assert(r.playing && r.amp==0x103 && r.player==0x2046);
}
static void request(Route& r,Control& c,Msg& m) {
    assert(c.step(r,me,100,true,m)==None);
    assert(c.step(r,me,430,true,m)==None);
    assert(c.step(r,me,500,true,m)==Get);
    assert(m.src==me && m.dst==0x2046 && m.opType==kOpGet && m.data.empty());
}
static void cycle(uint8_t slot,uint8_t channels,uint8_t sampling,Action expected) {
    Route r={}; Control c={}; Msg m;
    setup(r);
    uint8_t body[]={slot,2,0xff,channels,0,0,16,sampling};
    View v={0,2,0,me,0x2046,0x24,0x40,0xc2a,kOpStatus,0,body,8,90};
    r.receive(v,kNormal); // cached before our Get
    request(r,c,m);
    assert(c.step(r,me,550,true,m)==None);
    v.rxMs=580; r.receive(v,kNormal);
    assert(c.step(r,me,600,true,m)==expected);
    if (expected==Report) {
        const uint8_t want[]={2,2,255,13,0,0,16,2};
        assert(m.dst==0x103 && m.src==me && m.fblock==0x24 && m.inst==0x40 &&
               m.fkt==0xc2a && m.opType==kOpStatus && m.data.size()==8 && !memcmp(&m.data[0],want,8));
        c.sent=true;
        v.src=me; v.dst=0x103; v.data=want;
        r.receive(v,kNormal); // ignore loopback
    }
    for (unsigned i=700;i<5000;i+=100) assert(c.step(r,me,i,true,m)==None);
    assert(c.step(r,me,5100,false,m)==(expected==Report ? Restore : None));
    if (expected==Report) assert(m.dst==r.amp && m.src==me && !memcmp(&m.data[0],body,8));
    assert(c.step(r,me,5200,false,m)==None);
}
static void test_f3(uint8_t slot,Action expected) {
    Route r={}; Control c={}; Msg m;
    r.f3=true;
    const uint8_t entries[]={4,0,0,0, 3,1,2,0x22, 0x46,0x20,0x40,0x24,
                             0x47,0x20,0x53,0x24, 0x45,0x10,0x50,0x24};
    r.registry(entries,sizeof entries);
    View v={0,2,0,me,0x100e,3,0,0xc03,kOpStatus,0,source,5,50};
    r.receive(v,kNormal);
    assert(!r.playing && r.player==0x1045 && c.step(r,me,100,true,m)==None);
    const uint8_t oe[]={0,0,0,0xf3,0};
    v.data=oe; r.receive(v,kNormal);
    assert(r.playing && c.step(r,me,100,true,m)==None);
    assert(c.step(r,me,500,true,m)==Get);
    assert(m.dst==0x1045 && m.inst==0x50 && m.fkt==0xc2a && m.opType==kOpGet);
    uint8_t body[]={slot,13,255,2,0,0,16,2};
    if (!slot) body[7]=255;
    View reply={0,2,0,me,0x1045,0x24,0x40,0xc2a,kOpStatus,0,body,8,580};
    r.receive(reply,kNormal);
    reply.inst=0x53; r.receive(reply,kNormal);
    assert(!r.updates);
    reply.inst=0x50; r.receive(reply,kNormal);
    assert(c.step(r,me,600,true,m)==expected);
    if (expected==Report) {
        const uint8_t want[]={1,13,255,13,0,0,16,2};
        assert(m.dst==0x103 && m.src==me && m.inst==0x50 && m.opType==kOpStatus &&
               m.data.size()==8 && !memcmp(&m.data[0],want,8));
        c.sent=true;
        assert(c.step(r,me,800,false,m)==Restore && m.inst==0x50 && !memcmp(&m.data[0],body,8));
    }
}
int main() {
    test_f3(0,Report);
    test_f3(1,Report);
    test_f3(2,Unknown);
    cycle(0,2,255,Report);
    cycle(1,2,2,Report);
    cycle(2,2,2,Report);
    cycle(2,13,2,Native);
    cycle(2,12,2,Unknown);
    cycle(3,2,2,Unknown);
    cycle(1,2,255,Unknown);
    Route r={}; Control c={}; Msg m;
    setup(r);
    request(r,c,m);
    uint8_t body[]={2,2,255,2,0,0,16,2};
    View v={0,2,0,me,0x2045,0x24,0x40,0xc2a,kOpStatus,0,body,8,580};
    r.receive(v,kNormal);
    v.src=0x2046; r.receive(v,kTxStatus);
    v.inst=0x0c; r.receive(v,kNormal);
    v.inst=0x40; v.len=7; r.receive(v,kNormal);
    assert(!r.updates);
    assert(c.step(r,me,800,true,m)==None);
    assert(c.step(r,me,1500,true,m)==Get);
    assert(c.step(r,me,2500,true,m)==Missing);
    assert(c.step(r,me,4000,true,m)==None);
    assert(c.step(r,me,4500,false,m)==None);
    request(r,c,m);
    v.len=8; r.receive(v,kNormal);
    assert(c.step(r,me,600,true,m)==Report);
    c.sent=true;
    v.dst=r.amp; r.receive(v,kNormal);
    assert(c.step(r,me,700,false,m)==None); // BMW has reclaimed the stream
    request(r,c,m);
    r.receive(v,kNormal);
    assert(c.step(r,me,600,true,m)==Report);
    c.sent=true;
    r.change(r.amp,r.player,false);
    assert(c.step(r,me,700,false,m)==None); // never restore into another source
    setup(r);
    r.registry(reg,sizeof(reg)-1);
    assert(!r.amp && !r.player);
    uint8_t collision[]={3,0,0,0,3,1,2,0x22,0x46,0x20,0x40,0x24,2,1,2,0x22};
    r.registry(collision,sizeof collision);
    assert(!r.amp && c.step(r,me,900,true,m)==None);
    fc_apac_live *wr=fc_apac_map(1), *rd=fc_apac_map(0);
    assert(wr && rd);
    fc_apac_delivered(wr,65,0xffffff00u);
    assert(fc_apac_fresh(100,rd->last) && !fc_apac_fresh(500,rd->last));
    fc_apac_delivered(wr,23,200);
    assert(!rd->last);
    fc_apac_delivered(wr,66,300);
    assert(rd->last==300);
    fc_apac_delivered(wr,1,400);
    assert(!rd->last);
    munmap(wr,sizeof *wr); munmap(rd,sizeof *rd); shm_unlink(FC_APAC_NAME);
    puts("FC143 idle/stereo/native 5.1, fallback, ownership, teardown and RAM OK");
}
