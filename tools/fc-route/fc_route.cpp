// Diagnostic client for the Music Collection in this F32. No route changes.
// No arbitrary message input. A newline requests a sample, EOF stops the tap.
#include "most/client.hpp"
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <fcntl.h>
#include <pthread.h>
using namespace nbt::most;

namespace {
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
unsigned hdd, me;
bool registrySeen;
const unsigned HDD = 0x2440;

unsigned owner(const uint8_t* p, unsigned len) {
    if (len < 4 || rdLe32(p) > (len-4)/4) return 0;
    unsigned match = 0;
    for (unsigned i=0; i<rdLe32(p); i++) {
        const unsigned addr = rdLe16(p+4+i*4);
        if (rdLe16(p+6+i*4) != HDD) continue;
        if (addr < 0x2000 || addr > 0x20ff || (match && addr != match)) return 0;
        match = addr;
    }
    return match;
}

void registry(uint32_t id, const uint8_t* p, uint32_t len, void*) {
    if (id != kAttrRegistry) return;
    unsigned addr = owner(p,len);
    pthread_mutex_lock(&lock);
    registrySeen = true;
    hdd = addr;
    pthread_mutex_unlock(&lock);
    if (len < 4 || rdLe32(p) > (len-4)/4) return;
    unsigned shown=0;
    for (unsigned i=0; i<rdLe32(p) && shown<48; i++) {
        const unsigned node=rdLe16(p+4+i*4);
        if (node < 0x0100 || node > 0x01ff) continue;
        printf("FC NODE addr=%04X key=%04X\n",node,rdLe16(p+6+i*4));
        ++shown;
    }
}

void tap(const View& v, MsgClass cls, void*) {
    if (v.fblock==3 && !v.inst && v.fkt==0xc03 && v.op==kOpStatus &&
        cls==kNormal && v.len>=2 && (v.len-2)%3==0) {
        int state=-1;
        for (size_t i=2;i+2<v.len;i+=3)
            if (!v.data[i] && v.data[i+1]==0xfc) state=v.data[i+2];
        printf("FC SOURCE t=%u state=%d\n",v.rxMs,state);
        return;
    }
    if (v.fblock != 0x24 || (v.inst != 0x40 && v.inst != 0x0c)) return;
    if (cls == kNormal && v.fkt == 1 && v.op == kOpSet && v.len == 5 &&
        v.data[3] == 0x0c && v.data[4] == 0x2a) {
        printf("FC SUB t=%u src=%04X dst=%04X inst=%02X ctrl=%02X listener=%02X%02X\n",
               v.rxMs,v.src,v.dst,v.inst,v.data[0],v.data[1],v.data[2]);
        return;
    }
    if (v.inst != 0x40 && v.fkt != 0xc2a) return;
    if (cls == kTxStatus) {
        if (v.fkt == 0xc2a || v.fkt == 0xc8f)
            printf("FC TXS t=%u fid=%03X status=%u\n",v.rxMs,v.fkt,v.varVal);
        return;
    }
    if (cls == kNoInfo && v.fkt == 0xc2a && v.op == kOpStatus && v.len==8) {
        printf("FC OBS t=%u src=%04X dst=%04X inst=%02X slot=%u channels=%02X\n",
               v.rxMs,v.src,v.dst,v.inst,v.data[0],v.data[3]);
        return;
    }
    if (cls != kNormal) return;
    pthread_mutex_lock(&lock);
    // Fallback only if the server never delivered a registry. Never guess a fixed address.
    if (!registrySeen && v.op == kOpStatus && v.fkt == 0xc8e && v.len == 10 &&
        v.src >= 0x2000 && v.src <= 0x20ff && v.src != me) hdd=v.src;
    const unsigned addr=hdd, local=me;
    pthread_mutex_unlock(&lock);
    if (v.fkt == 0xc8e && v.op == kOpStatus && v.len == 10 && v.src == addr) {
        // Only report motion of BMW's play position, never a title or a track ID.
        static uint32_t last;
        static bool havePos;
        const uint32_t pos=(uint32_t(v.data[2])<<24) | (v.data[3]<<16) | (v.data[4]<<8) | v.data[5];
        printf("FC POS t=%u move=%d\n",v.rxMs,havePos ? (pos>last)-(pos<last) : 0);
        last=pos;
        havePos=true;
        return;
    }
    if (v.fkt == 0xc2a && v.op == kOpStatus && v.len == 8) {
        // Keep spontaneous notifications even if the registry is late or absent.
        const unsigned own = v.inst==0x40 && addr && v.src==addr && local && v.dst==local;
        printf("FC EQ t=%u own=%u src=%04X dst=%04X inst=%02X slot=%u type=%02X fmt=%02X channels=%02X rate=%02X%02X bits=%02X sample=%02X\n",
               v.rxMs,own,v.src,v.dst,v.inst,v.data[0],v.data[1],v.data[2],v.data[3],v.data[4],v.data[5],v.data[6],v.data[7]);
        return;
    }
    if (!addr || v.inst != 0x40) return;
    if (v.fkt == 0x103 && v.len == 2 &&
        ((v.src == addr && v.op == kOpStatus) || (v.dst == addr && v.op == kOpSetGet))) {
        printf("FC ACT t=%u op=%X slot=%u activity=%u\n",v.rxMs,v.op,v.data[0],v.data[1]);
        return;
    }
    if (v.src != addr || (v.fkt != 0xc2a && v.fkt != 0xc8f)) return;
    unsigned own = local && v.dst == local;
    if (v.op == kOpError) {
        printf("FC ERROR t=%u fid=%03X own=%u code=%d\n",v.rxMs,v.fkt,own,v.len ? int(v.data[0]) : -1);
        return;
    }
    if (v.op != kOpStatus) return;
    if (v.fkt == 0xc8f && v.len == 1) {
        printf("FC PLAYER t=%u own=%u state=%02X\n",v.rxMs,own,v.data[0]);
    } else printf("FC LENGTH t=%u fid=%03X own=%u bytes=%u\n",v.rxMs,v.fkt,own,(unsigned)v.len);
}

#ifndef HOST_TEST
void sample(Client& client, unsigned n) {
    int fd = open("/dev/sysregs/AUDIO_CHANNEL_0", O_RDONLY|O_NONBLOCK);
    uint16_t code=0;
    int value=-1;
    if (fd>=0) {
        if (read(fd,&code,sizeof(code))==sizeof(code)) value=code;
        close(fd);
    }
    pthread_mutex_lock(&lock);
    const unsigned addr=hdd,local=me,known=registrySeen;
    pthread_mutex_unlock(&lock);
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    unsigned t=unsigned(ts.tv_sec)*1000u+unsigned(ts.tv_nsec/1000000);
    printf("FC BEGIN n=%u addr=%04X registry=%u reg=%d t=%u\n",n,addr,known,value,t);
    if (addr && local && addr!=local && client.state()==kUp && client.deviceId()==local) {
        const unsigned properties[]={0xc8f,0xc2a};
        for (int i=0;i<2;i++) {
            Msg m;
            m.dst=addr; m.src=0; m.fblock=0x24; m.inst=0x40; m.fkt=properties[i];
            m.txType=0; m.varTag=1; m.varVal=0; m.opType=kOpGet; m.hdrTag=0xffff;
            printf("FC GET fid=%03X sent=%d\n",m.fkt,int(client.send(m)));
            usleep(300000);
        }
        usleep(700000);
    }
    printf("FC END n=%u\n",n);
}
#endif
}
#ifndef HOST_TEST
int main() {
    setvbuf(stdout,NULL,_IOLBF,0);
    alarm(480);
    static Client client;
    bool started = client.setInfoTap(registry,NULL) && client.setTap(tap,NULL) && client.start("NBT_FC_ROUTE");
    for (int i=0;started && i<50 && client.state()!=kUp;i++) usleep(100000);
    unsigned local=started && client.state()==kUp ? client.deviceId() : 0;
    printf("FC LINK device=%04X\n",local);
    pthread_mutex_lock(&lock);
    me=local;
    pthread_mutex_unlock(&lock);
    usleep(1200000);
    puts("FC READY");
    for (unsigned n=1;n<=10 && getchar()=='\n';n++) sample(client,n);
    _exit(0);
}
#endif
