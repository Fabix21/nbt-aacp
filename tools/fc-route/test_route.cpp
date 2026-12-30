// g++ -Isrc/android_auto/knob/ref tools/fc-route/test_route.cpp -pthread -o /tmp/fc-test
#define HOST_TEST
#include "fc_route.cpp"
#include <assert.h>

int main() {
    // Sender observed in the F32 trace. Do not hard-code it in the actual probe.
    uint8_t bytes[]={2,0,0,0,0x45,0x20,0x0c,0x24,0x46,0x20,0x40,0x24};
    assert(owner(bytes,12)==0x2046);
    assert(!owner(bytes,11));
    bytes[6]=0x40;
    assert(!owner(bytes,12));
    bytes[6]=0x0c;
    bytes[9]=0x10;
    assert(!owner(bytes,12));
    bytes[9]=0x20;
    uint8_t data[]={2,2,255,13,0,0,16,2,0,0};
    View v={0,2,0,0x2067,0x2046,0x24,0x40,0xc8e,kOpStatus,0,data,10,101};
    me=0x2067;
    tap(v,kNormal,0);
    assert(hdd==0x2046);
    registry(kAttrRegistry,bytes,11,0);
    tap(v,kNormal,0);
    assert(!hdd);
    registry(kAttrRegistry,bytes,12,0);
    v.fkt=0xc2a;
    v.len=8;
    tap(v,kNormal,0);
    v.data=data;
    data[3]=2;
    tap(v,kNormal,0);
    v.len=7;
    tap(v,kNormal,0);
    v.len=8;
    tap(v,kTxStatus,0);
    v.inst=0x0c;
    tap(v,kNormal,0);
    v.inst=0x40;
    v.src=0x2045;
    tap(v,kNormal,0);
    v.src=0x2046;
    v.fkt=0x103;
    v.len=2;
    tap(v,kNormal,0);
    uint8_t reg[]={2,0,0,0,0x02,0x01,0xaa,0xbb,0x46,0x20,0x40,0x24};
    registry(kAttrRegistry,reg,sizeof(reg),0);
    assert(hdd==0x2046);
    uint8_t sub[]={1,1,2,12,42};
    v.data=sub;
    v.src=0x0102; v.dst=0x2045; v.inst=0x0c;
    v.fkt=1; v.op=kOpSet; v.len=5;
    tap(v,kNormal,0);
    v.len=4;
    tap(v,kNormal,0);
    v.len=5;
    sub[4]=3;
    tap(v,kNormal,0);
    assert(hdd==0x2046);
    uint8_t src[]={0,0,0,0xfc,0};
    v.data=src; v.src=0x100e; v.inst=0; v.fblock=3; v.fkt=0xc03; v.op=kOpStatus;
    tap(v,kNormal,0);
    v.len=4;
    tap(v,kNormal,0);
    v.len=2;
    tap(v,kNormal,0);
    return 0;
}
