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
namespace nbt {
DsiClient::DsiClient() {}
namespace most {
Client::Client() {}
LinkState Client::state() const { return kUp; }
unsigned Client::deviceId() const { return 0x2033; }
bool Client::send(const Msg& m) {
    assert(m.dst==0x100e && m.fblock==3 && !m.inst && m.fkt==0x053 && m.opType==6);
    assert(m.data.size()==4 && !m.data[2] && m.data[3]==0xfc);
    ++builds;
    return true;
}
}}
#define main unused_knob_main
#define clock_gettime fakeClock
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
    fclose(keys);
    for (const char* path : {"nbt-aa-source","nbt-aa-media","nbt-aa-state","nbt-aa-out-open"})
        unlink(path);
    assert(!chdir("/") && !rmdir(tmp));
    puts("00FC knob replay: five 120s cycles, manual pause, iPhone call and radio OK");
}
