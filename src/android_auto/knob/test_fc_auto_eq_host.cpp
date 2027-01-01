// g++ -Iref -pthread test_fc_auto_eq_host.cpp -o /tmp/surround && /tmp/surround
#define SURROUND_TEST
#include "../../carplay/surround/most_layout.hpp"
#include <assert.h>

using namespace surround;
static const unsigned me=0x2068;
static const uint8_t reg[]={2,0,0,0, 3,1,2,0x22, 0x46,0x20,0x40,0x24};
static const uint8_t source[]={0,0,0,0xfc,0};
static void setup(Route& r) {
    r.registry(reg,sizeof reg);
    View v={0,2,0,me,0x100e,3,0,0xc03,kOpStatus,0,source,5,50};
    r.receive(v,kNormal);
    assert(r.playing && r.amp==0x103 && r.player==0x2046);
}
static void request(Route& r,Control& c,Msg& m,bool ok=true) {
    assert(c.step(r,me,100,true,m)==None);
    assert(c.step(r,me,430,true,m)==None);
    assert(c.step(r,me,500,true,m)==Get);
    assert(m.src==me && m.dst==0x2046 && m.opType==kOpGet && m.data.empty());
    c.queued(Get,ok,500);
}
static void rejected_get() {
    Route r={}; Control c={}; Msg m;
    setup(r);
    request(r,c,m,false);
    const uint8_t body[]={2,2,255,2,0,0,16,2};
    View v={0,2,0,me,0x2046,0x24,0x40,0xc2a,kOpStatus,0,body,8,580};
    r.receive(v,kNormal);
    assert(c.step(r,me,600,true,m)==None);
    assert(c.lost==1);
    assert(!c.snapshot(r,600,true).bmwKind);
    assert(c.step(r,me,1500,true,m)==Get);
    c.queued(Get,true,1500);
    assert(c.step(r,me,1520,true,m)==None);
    v.rxMs=1540; r.receive(v,kNormal);
    assert(c.step(r,me,1600,true,m)==Report);
    assert(c.snapshot(r,1600,true).bmwKind==ActiveReply);
    assert(!c.snapshot(r,1600,true).bmwToAmp);
    assert(!c.snapshot(r,1600,true).txSrc);
    c.queued(Report,true,1600);
    assert(c.snapshot(r,1620,true).txSrc==2);
    assert(!c.snapshot(r,1630,false).bmwKind);
    v.rxMs=1640; r.receive(v,kNormal);
    assert(!c.snapshot(r,1650,true).bmwKind);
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
        c.queued(Report,true,600);
        v.src=me; v.dst=0x103; v.data=want;
        r.receive(v,kNormal); // ignore loopback
    }
    for (unsigned i=700;i<5000;i+=100) assert(c.step(r,me,i,true,m)==None);
    assert(c.step(r,me,5100,false,m)==(expected==Report ? Restore : None));
    if (expected==Report) assert(m.dst==r.amp && m.src==me && !memcmp(&m.data[0],body,8));
    c.queued(Restore,true,5100);
    assert(c.step(r,me,5500,false,m)==None);
}
static void test_f3(uint8_t slot,Action expected,bool wide=false) {
    assert(surround_f3_mode(surround_f3_setting("f3-slots"))==NBT_F3_SLOTS_ONLY);
    assert(surround_f3_mode(surround_f3_setting("f3-51"))==NBT_F3_SURROUND);
    assert(!surround_f3_mode(surround_f3_setting("f3")));
    assert(!surround_f3_mode(surround_f3_setting("f3-slots-x")));
    assert(surround_f3_mode(surround_f3_setting("f3-wide"))==3);
    assert(!surround_f3_mode(surround_f3_setting("f3-wide-x")));
    assert(!surround_f3_mode("30"));
    assert(!surround_f3_mode("2x") && !surround_f3_mode(NULL));
    Route r={}; Control c={}; Msg m;
    r.f3=true;
    r.wide=wide;
    const uint8_t entries[]={4,0,0,0, 3,1,2,0x22, 0x46,0x20,0x40,0x24,
                             0x47,0x20,0x53,0x24, 0x45,0x10,0x50,0x24};
    r.registry(entries,sizeof entries);
    assert(r.hdd==0x2046 && r.oe==0x1045 && r.player==r.oe);
    View v={0,2,0,me,0x100e,3,0,0xc03,kOpStatus,0,source,5,50};
    r.receive(v,kNormal);
    assert(!r.playing && r.player==0x1045 && c.step(r,me,100,true,m)==None);
    const uint8_t oe[]={0,0,0,0xf3,0};
    v.data=oe; r.receive(v,kNormal);
    assert(r.playing && c.step(r,me,100,true,m)==None);
    assert(c.step(r,me,500,true,m)==Get);
    assert(m.dst==0x1045 && m.inst==0x50 && m.fkt==0xc2a && m.opType==kOpGet);
    c.queued(Get,true,500);
    uint8_t body[]={slot,13,255,2,0,0,16,2};
    if (!slot) body[7]=255;
    View reply={0,2,0,me,0x1045,0x24,0x40,0xc2a,kOpStatus,0,body,8,580};
    r.receive(reply,kNormal);
    reply.inst=0x53; r.receive(reply,kNormal);
    assert(!r.updates);
    reply.inst=0x50; r.receive(reply,kNormal);
    assert(c.step(r,me,600,true,m)==expected);
    const surround_eq eq=c.snapshot(r,630,true);
    assert(eq.bmwKind==(slot ? ActiveReply : ResetReply) && eq.bmwSrc==slot &&
           eq.bmwLayout==2 && eq.bmwAgeMs==50 && !eq.txSrc);
    if (expected==Report) {
        const uint8_t want[]={uint8_t(slot==2 ? 2 : 1),13,255,13,0,0,16,2};
        assert(m.dst==0x103 && m.src==me && m.inst==0x50 && m.opType==kOpStatus &&
               m.data.size()==8 && !memcmp(&m.data[0],want,8));
        c.queued(Report,true,600);
        assert(c.snapshot(r,700,true).txSrc==want[0]);
        assert(c.step(r,me,800,false,m)==Restore && m.inst==0x50 && !memcmp(&m.data[0],body,8));
    }
}
static void failures_and_resume() {
    Route r={}; Control c={}; Msg m;
    setup(r);
    request(r,c,m);
    const uint8_t body[]={2,13,255,2,0,0,16,2};
    View v={0,2,0,me,0x2046,0x24,0x40,0xc2a,kOpStatus,0,body,8,580};
    r.receive(v,kNormal);
    assert(c.step(r,me,600,true,m)==Report);
    c.queued(Report,false,600);
    assert(c.step(r,me,700,true,m)==None);
    assert(c.step(r,me,900,true,m)==Get);
    c.queued(Get,true,900);
    assert(c.step(r,me,950,true,m)==None);
    v.rxMs=990; r.receive(v,kNormal);
    assert(c.step(r,me,1000,true,m)==Report);
    c.queued(Report,true,1000);
    assert(c.step(r,me,1100,false,m)==Restore);
    c.queued(Restore,false,1100);
    assert(c.step(r,me,1200,false,m)==None);
    assert(c.step(r,me,1400,false,m)==Restore && !memcmp(&m.data[0],body,8));
    c.queued(Restore,true,1400);
    assert(!c.sent && c.lost==2);
    // Repeated navigation, pause and call interruptions. Tick wrap is intentional.
    for(unsigned i=0;i<10000;++i) {
        uint32_t t=0xffffff00u+1000*i;
        assert(c.step(r,me,t,true,m)==None);
        assert(c.step(r,me,t+400,true,m)==Get);
        c.queued(Get,true,t+400);
        v.rxMs=t+450; r.receive(v,kNormal);
        assert(c.step(r,me,t+500,true,m)==Report);
        c.queued(Report,true,t+500);
        assert(c.step(r,me,t+600,false,m)==Restore);
        c.queued(Restore,true,t+600);
    }
    request(r,c,m);
    v.rxMs=580; r.receive(v,kNormal);
    assert(c.step(r,me,600,true,m)==Report);
    c.queued(Report,true,600);
    assert(c.step(r,me,700,false,m)==Restore);
    c.queued(Restore,false,700);
    v.dst=r.amp; r.receive(v,kNormal);
    v.dst=me; r.receive(v,kNormal);
    assert(c.step(r,me,1200,false,m)==None && !c.sent);
    request(r,c,m);
    for(unsigned i=0;i<3;i++) {
        unsigned t=600+400*i;
        v.rxMs=t-10; r.receive(v,kNormal);
        assert(c.step(r,me,t,true,m)==Report);
        c.queued(Report,false,t);
        assert(c.step(r,me,t+300,true,m)==(i==2 ? None : Get));
        if (i<2) c.queued(Get,true,t+300);
    }
    assert(c.step(r,me,8000,true,m)==None && !c.sent);
    assert(c.step(r,me,8100,false,m)==None);
}
int main() {
    rejected_get();
    failures_and_resume();
    for(unsigned src=0;src<=0xffff;src++) {
        assert(surround_eq_source(src,0)==(src==0xfc));
        assert(surround_eq_source(src,1)==(src==0xfc || src==0xf3));
        assert(surround_buffered(src,0)==(src==0xfc || src==0x123));
    }
    test_f3(0,Report);
    test_f3(1,Report);
    test_f3(2,Unknown);
    test_f3(2,Report,true);
    test_f3(1,Report,true);
    test_f3(0,Report,true);
    cycle(0,2,255,Report);
    cycle(1,2,2,Report);
    cycle(2,2,2,Report);
    cycle(2,13,2,Native);
    cycle(3,13,2,Unknown);
    cycle(0,13,255,Unknown);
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
    c.queued(Get,false,1500);
    assert(c.step(r,me,2500,true,m)==Missing);
    assert(c.step(r,me,4000,true,m)==None);
    assert(c.step(r,me,4500,false,m)==None);
    request(r,c,m);
    v.len=8; r.receive(v,kNormal);
    assert(c.step(r,me,600,true,m)==Report);
    c.queued(Report,true,600);
    v.dst=r.amp; r.receive(v,kNormal);
    assert(c.step(r,me,700,false,m)==None); // BMW has reclaimed the stream
    request(r,c,m);
    r.receive(v,kNormal);
    assert(c.step(r,me,600,true,m)==Report);
    assert(c.snapshot(r,601,true).bmwToAmp);
    c.queued(Report,true,600);
    r.change(r.amp,r.player,false);
    assert(c.step(r,me,700,false,m)==None); // never restore into another source
    setup(r);
    const uint8_t ambiguous[]={4,0,0,0, 3,1,2,0x22, 0x46,0x20,0x40,0x24,
                               0x47,0x20,0x50,0x24, 0x45,0x10,0x50,0x24};
    r.registry(ambiguous,sizeof ambiguous);
    assert(r.hdd==0x2046 && !r.oe && r.player==r.hdd);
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
    fc_apac_delivered(wr,0,350);
    assert(rd->last==300); // No samples on one buffered tick is not a switch to stereo.
    fc_apac_delivered(wr,1,400);
    assert(!rd->last);
    munmap(wr,sizeof *wr); munmap(rd,sizeof *rd); shm_unlink(FC_APAC_NAME);
    puts("Surround idle/stereo/native 5.1, fallback, ownership, teardown and RAM OK");
}
