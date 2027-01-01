// Linux host replay. Exercise onSource, the recovery poll, the real FIFO
// key encoding and the ConnectionMaster request. No DSI backend is linked.
#include "most/client.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <time.h>
#include <unistd.h>
#include <string>

static long long tick;
static int fakeClock(clockid_t, timespec *t) {
    t->tv_sec=tick/1000; t->tv_nsec=(tick%1000)*1000000; return 0;
}
static const char* localFile(const char* path) {
    assert(!strncmp(path,"/fs/ram3/",9) && !strchr(path+9,'/'));
    return path+9;
}
static FILE* localOpen(const char* path,const char* mode) { return fopen(localFile(path),mode); }
static int localAccess(const char* path,int mode) { return access(localFile(path),mode); }
static int localUnlink(const char* path) { return unlink(localFile(path)); }
static int builds;
static unsigned target=0xfc;
static bool simulate=false;
static int fakeSleep(unsigned micros);
static std::vector<std::vector<uint8_t> > writes, reads;
namespace nbt {
DsiClient::DsiClient() {}
bool DsiClient::open(const char* iface,const char* role,int a,int b) {
    assert(!strcmp(iface,"DMMAudioManagement") && !strcmp(role,"AudioManagement") && a==1 && !b);
    return true;
}
void DsiClient::setCallbacks(AttachedCb a,DataCb d,void* u) { assert(a && d && !u); }
bool DsiClient::setNotification(uint32_t id) { assert(id==0x80000000u || id==0x80000002u); return true; }
bool DsiClient::sendRequest(uint32_t id,const std::vector<uint8_t>& v) {
    if(id==6) { assert(v.size()==4); reads.push_back(v); }
    else { assert(!id && v[0]==0x88); writes.push_back(v); }
    return true;
}
namespace most {
Client::Client() {}
LinkState Client::state() const { return kUp; }
unsigned Client::deviceId() const { return 0x2033; }
bool Client::send(const Msg& m) {
    assert(m.dst==0x100e && m.fblock==3 && !m.inst && m.fkt==0x053 && m.opType==6);
    assert(m.data.size()==4 && !m.data[2] && m.data[3]==target);
    ++builds;
    return true;
}
}}
#define main unused_knob_main
#define clock_gettime fakeClock
#define usleep fakeSleep
#define fopen localOpen
#define access localAccess
#define unlink localUnlink
#define opendir(path) ((DIR*)0)
#define CP103_AUTO_EQ
#include "nbt_knob.cpp"
#undef main
#undef fopen
#undef access
#undef unlink
#undef opendir
#undef clock_gettime
#undef usleep
#undef printf

static void file(const char* name,const char* text) {
    FILE* f=fopen(name,"w");
    assert(f); fputs(text,f); fclose(f);
}
static void status(long long ms, int source) {
    tick=ms;
    uint8_t bytes[]={0,0,0,(uint8_t)source,0};
    nbt::most::View v={};
    v.src=0x100e; v.fblock=3; v.fkt=0xc03; v.op=12;
    v.len=source<0 ? 2 : 5; v.data=bytes;
    onSource(v,NULL);
}
static nbt::most::Client *bus;
static int scenario;
static int fakeSleep(unsigned micros) {
    tick+=micros/1000;
    if(!simulate) return 0;
    if(scenario==1 && tick>=wide::began+40) clearOutWant();
    auxPendingIfNeeded(*bus);
    if(wide::phase==wide::Building && scenario==0) status(tick,0xf3);
    return 0;
}
static void wideChecks(nbt::most::Client& most) {
    const std::vector<uint8_t> oe={0x88,0,0,0,2,0,0,0,9,0,0,0,'A','u','x','I','n','O','E','1',0,1};
    const std::vector<uint8_t> hd={0x6c,0,0,0,2,0,0,0,10,0,0,0,'A','u','x','I','n','H','D','D','1',0,0,0,2,0,0,0};
    target=g_auxSource=0xf3;
    bus=&most; g_fcRecovery=false; wide::enabled=true;
    for(scenario=0;scenario<6;++scenario) {
        wide::phase=wide::Idle; wide::plan=f3wide::Plan();
        writes.clear(); reads.clear(); builds=0;
        status(tick+3000,-1);
        assert(requestSource(most,0xf3));
        auxPendingIfNeeded(most);
        assert(wide::phase==wide::Reading && !builds);
        wide::attached(&wide::client,NULL);
        assert(reads.size()==2 && reads[0][0]==0x88 && reads[1][0]==0x6c);
        wide::data(&wide::client,0x200,f3wide::mapping,0,hd.data(),hd.size(),NULL);
        std::vector<uint8_t> v=oe;
        if(scenario==3) v.back()=2;
        if(scenario==4) v[17]='Z';
        if(scenario==5) { tick+=900; auxPendingIfNeeded(most); }
        simulate=true;
        wide::data(&wide::client,0x200,f3wide::mapping,0,v.data(),v.size(),NULL);
        simulate=false;
        auxPendingIfNeeded(most);
        assert(wide::phase==wide::Finished);
        assert(builds==(scenario==1 ? 0 : 1));
        if(scenario<=2) {
            v.back()=2;
            assert(writes.size()==2 && writes[0]==v && writes[1]==oe && reads.size()==4);
        } else assert(writes.empty());
        clearOutWant();
    }
    puts("F3 wide: OE1 only, success, cancellation, missing C03, mismatched maps and late reply OK");
}
int main() {
    char tmp[]="/tmp/nbt-source-XXXXXX";
    assert(mkdtemp(tmp) && !chdir(tmp));
    file("nbt-aa-state","state=running\nkind=carplay\n");
    file("nbt-aa-media","2\n");
    FILE* keys=tmpfile();
    assert(keys);
    g_fd=fileno(keys);
    g_auxSource=0xfc;
    g_fcRecovery=true;
    nbt::most::Client most;
    status(96048,0xfc);
    status(355890,-1);
    status(355891,-1);
    assert(g_lastSource==-2 && !g_sent && !g_wePaused);
    for (tick=355900;tick<357600;tick+=50) fcRecoveryIfNeeded(most);
    assert(!builds && !access("nbt-aa-out-want",F_OK));
    file("nbt-aa-out-open","");
    for (;tick<358400;tick+=50) fcRecoveryIfNeeded(most);
    assert(builds==1 && !g_sent);
    status(358400,0xfc);
    tick+=100; fcRecoveryIfNeeded(most);
    assert(!g_sent && !g_wePaused && access("nbt-aa-out-want",F_OK)!=0);
    status(370000,-1);
    file("nbt-aa-media","3\n");
    tick+=1800; fcRecoveryIfNeeded(most);
    assert(builds==1 && !g_sent && !g_wePaused);
    file("nbt-aa-media","2\n");
    // Five two-minute intervals, including a real return after every gap.
    for (int i=0;i<5;++i) {
        const long long base=380000+123000LL*i;
        status(base,0xfc);
        for (tick=base+100;tick<base+120000;tick+=100) fcRecoveryIfNeeded(most);
        assert(builds==i+1 && !g_sent);
        status(base+120000,-1);
        for (;tick<base+122000;tick+=100) fcRecoveryIfNeeded(most);
        assert(builds==i+2 && !g_sent);
        status(base+122000,0xfc);
        tick+=100; fcRecoveryIfNeeded(most);
        assert(!g_sent && access("nbt-aa-out-want",F_OK)!=0);
    }
    // A call starting after the output opens must cancel the pending request.
    status(1000000,-1);
    tick+=1700; fcRecoveryIfNeeded(most);
    assert(!access("nbt-aa-out-want",F_OK));
    file("nbt-aa-phonecall","");
    tick+=100; fcRecoveryIfNeeded(most);
    unlink("nbt-aa-phonecall");
    tick+=100; fcRecoveryIfNeeded(most);
    assert(builds==6 && !g_sent && access("nbt-aa-out-want",F_OK)!=0);
    status(1010000,0xfc);
    status(1020000,-1);
    status(1020685,1);
    tick+=2000; fcRecoveryIfNeeded(most);
    assert(builds==6 && g_sent==2 && g_wePaused && g_lastSource==1);
    rewind(keys);
    char events[64]={};
    assert(fread(events,1,sizeof events,keys)==16);
    assert(!strcmp(events,"K 127 1\nK 127 0\n"));
    wideChecks(most);
    fclose(keys);
    for (const char* path : {"nbt-aa-source","nbt-aa-media","nbt-aa-state","nbt-aa-out-open"})
        unlink(path);
    assert(!chdir("/") && !rmdir(tmp));
    puts("00FC knob replay: five 120s cycles, manual pause, iPhone call and radio OK");
}
