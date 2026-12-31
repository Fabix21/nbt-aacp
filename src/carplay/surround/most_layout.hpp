// F32 local experiment. Report the format of our own stream, never impersonate a BMW client.
// C2A is a property with Get/Status/Error, not a writable channel control.
#ifndef NBT_MOST_LAYOUT_HPP
#define NBT_MOST_LAYOUT_HPP
#include "most/client.hpp"
#include "apac_monitor.h"
#include <stdio.h>
#ifndef SURROUND_TEST
#include "../../android_auto/knob/log_stamp.hpp"
#endif
namespace surround {
using namespace nbt::most;

struct Route {
    unsigned amp, player, generation, hdd, oe;
    bool playing, f3;
    unsigned source() const { return f3 ? 0xf3 : 0xfc; }
    unsigned instance() const { return surround_instance(source()); }
    uint8_t bytes[8];
    unsigned updates, recipient, ampUpdates;
    uint32_t when;
    void change(unsigned a,unsigned h,bool active) {
        if (amp==a && player==h && playing==active) return;
        amp=a; player=h; playing=active; ++generation; updates=ampUpdates=0;
    }
    // A duplicated or invalid owner invalidates only its own entry. Discovery
    // of another source never changes the source selected in iDrive.
    static void collect(unsigned& owner,unsigned addr,bool valid) {
        owner=valid && (!owner || owner==addr) ? addr : 0xffff;
    }
    void registry(const uint8_t *p,uint32_t len) {
        unsigned a=0;
        hdd=oe=0;
        if (len>=4 && rdLe32(p)<=(len-4)/4) {
            for (unsigned i=0;i<rdLe32(p);++i) {
                unsigned addr=rdLe16(p+4+i*4), key=rdLe16(p+6+i*4);
                if (key==0x2202) collect(a,addr,(addr>>8)==1);
                if (key==0x2440) collect(hdd,addr,(addr>>8)==0x20);
                if (key==0x2450) collect(oe,addr,(addr>>8)==0x20 || (addr>>8)==0x10);
            }
        }
        if (hdd==0xffff) hdd=0;
        if (oe==0xffff) oe=0;
        change(a==0xffff ? 0 : a,f3 ? oe : hdd,playing);
    }
    void receive(const View& v,MsgClass cls) {
        if (cls!=kNormal && cls!=kNoInfo) return;
        if (v.src==0x100e && v.fblock==3 && !v.inst && v.fkt==0xc03 && v.op==kOpStatus) {
            change(amp,player,v.len==5 && !v.data[0] && !v.data[1] && !v.data[2] &&
                   v.data[3]==source() && !v.data[4]);
        } else if (playing && player && v.src==player && v.fblock==0x24 && v.inst==instance() &&
                   v.fkt==0xc2a && v.op==kOpStatus && v.len==8) {
            memcpy(bytes,v.data,8);
            recipient=v.dst;
            when=v.rxMs;
            ++updates;
            if (v.dst==amp) ++ampUpdates;
        }
    }
};

enum Action { None, Get, Report, Restore, Missing, Native, Unknown };
struct Control {
    unsigned generation, device, seen, gets;
    bool requested, sent, done, tracking;
    uint32_t started, asked;
    uint8_t base[8];
    unsigned owner, failures, lost;
    bool restoring;
    uint32_t retryAt;
    // A queued status is still not an acknowledgement from the amplifier.
    // Retry a rejected report via a fresh Get. Restore only on the same route.
    void queued(Action act,bool ok,uint32_t now) {
        if (act!=Restore && act!=Report) return;
        if (!ok) {
            ++lost;
            retryAt=now;
            if (++failures>=3) {
                sent=restoring=false;
                done=true;
            } else if (act==Report) {
                done=requested=false;
                gets=0;
            }
            return;
        }
        failures=0;
        sent=(act==Report);
        restoring=false;
        done=sent;
    }
    Action step(const Route& r,unsigned local,uint32_t now,bool apac,Msg& m) {
        if (generation!=r.generation || device!=local) {
            *this=Control();
            generation=r.generation;
            device=local;
        }
        if (!local || !r.playing || !r.amp || !r.player || local==r.player || local==r.amp) return None;
        m.src=local; m.txType=0; m.varTag=1; m.varVal=0; m.hdrTag=0xffff;
        m.fblock=0x24; m.inst=r.instance(); m.fkt=0xc2a; m.data.clear();
        // A subsequent BMW report takes precedence, even if another reply followed it.
        if (sent && r.ampUpdates!=owner) {
            sent=restoring=false;
            done=true;
        }
        if (!apac) {
            tracking=requested=false;
            gets=0;
            if (!sent) { failures=0; done=false; return None; }
            if (restoring && now-retryAt<250) return None;
            restoring=true;
            retryAt=now;
            m.dst=r.amp; m.opType=kOpStatus; m.data.assign(base,base+8);
            return Restore;
        }
        if (restoring) { restoring=false; failures=0; }
        if (done || sent || (failures && now-retryAt<250)) return None;
        if (!tracking) { tracking=true; started=now; return None; }
        if (now-started<350) return None;
        if (requested && r.updates!=seen && (r.recipient==local || r.recipient==r.amp) &&
            now-r.when<=900 && uint32_t(r.when-asked)<1000) {
            done=true;
            seen=r.updates;
            owner=r.ampUpdates;
            memcpy(base,r.bytes,8);
            if (base[3]==0x0d) return Native;
            // BMW's Reset and SendEQ uses SrcNr 0 and unknown sampling frequency.
            // Active SendEQ uses 02 for the factory 44.1 kHz output.
            bool idle=base[0]==0 && base[7]==0xff;
            bool stereo=(base[0]==1 || (!r.f3 && base[0]==2)) && base[7]==2;
            if (base[3]!=2 || (!idle && !stereo) || base[2]!=0xff ||
                base[4] || base[5] || base[6]!=16)
                return Unknown;
            m.dst=r.amp; m.opType=kOpStatus; m.data.assign(base,base+8);
            // AuxInOE1 has only SrcNr 1. HDD uses SrcNr 2 for multichannel.
            m.data[0]=r.f3 ? 1 : 2; m.data[3]=0x0d; m.data[7]=2;
            return Report;
        }
        if (requested && now-asked<1000) return None;
        if (gets>=2) { done=true; return Missing; }
        requested=true; asked=now; ++gets; seen=r.updates;
        m.dst=r.player; m.opType=kOpGet;
        return Get;
    }
};

#ifndef SURROUND_TEST
static pthread_mutex_t mx=PTHREAD_MUTEX_INITIALIZER;
static Route route;
static Control ctl;
static surround_eq_live *status;
static void open_status() { status=surround_eq_map(1); }
static void close_status() {
    if (status) { munmap(status,sizeof *status); status=NULL; shm_unlink(EQ_STATUS_NAME); }
}
static void info(const uint8_t *p,uint32_t len) {
    pthread_mutex_lock(&mx);
    route.registry(p,len);
    pthread_mutex_unlock(&mx);
}
static void tap(const View& v,MsgClass cls) {
    if (v.fblock!=3 && v.fblock!=0x24) return;
    if (v.fblock==0x24 && v.inst==route.instance() && v.fkt==0xc2a &&
        (cls==kTxStatus || v.op==kOpError))
        stamped("[Surround] C2A %04X->%04X txs=%d var=%u err=%d\n",v.src,v.dst,
               int(cls==kTxStatus),v.varVal,v.op==kOpError && v.len ? int(v.data[0]) : -1);
    if (v.fblock==0x24 && v.inst==route.instance() && v.fkt==1 && v.op==kOpSet &&
        cls==kNormal && v.len==5 && v.data[3]==12 && v.data[4]==42)
        stamped("[Surround] C2A subscription ctrl=%u listener=%02X%02X owner=%04X\n",
                v.data[0],v.data[1],v.data[2],v.dst);
    pthread_mutex_lock(&mx);
    route.receive(v,cls);
    pthread_mutex_unlock(&mx);
}
static bool fresh(uint32_t now,bool enabled) {
    static fc_apac_live *p;
    static uint32_t check;
    if (enabled && !p && now-check>=500) { p=fc_apac_map(0); check=now; }
    if (!p) return false;
    const uint32_t last=p->last;
    // The writer can advance just after the loop timestamp was sampled.
    // Require recent output throughout startup. Allow a short gap once reported.
    if (enabled && ((fc_apac_fresh(now,last) && (ctl.sent || now-last<200)) ||
                    (last && last-now<20))) return true;
    if (!enabled || now-check>=1000) { munmap(p,sizeof *p); p=NULL; }
    return false;
}
// Only the knob main loop sends. Playback and the DSI callbacks never wait for a reply.
static void poll(Client& client,uint32_t now,bool media) {
    const unsigned self=client.state()==kUp ? client.deviceId() : 0;
    pthread_mutex_lock(&mx);
    if (!self) { route.hdd=route.oe=0; route.change(0,0,false); }
    Route r=route;
    pthread_mutex_unlock(&mx);
    bool active=fresh(now,media && self && r.playing);
    static int prev=-1;
    if (ctl.generation!=r.generation || prev!=int(active)) {
        stamped("[Surround] source=%04X active=%d apac=%d amp22/02=%04X player24/%02X=%04X me=%04X\n",
               r.source(),r.playing,active,r.amp,r.instance(),r.player,self);
        prev=int(active);
    }
    Msg m;
    Action act=ctl.step(r,self,now,active,m);
    if (status) {
        surround_eq eq={now,r.source(),r.amp,r.player,(unsigned)r.playing,(unsigned)active,
                        r.updates ? (unsigned)r.bytes[3] : 0u,(unsigned)ctl.sent,ctl.lost,r.hdd,r.oe};
        surround_publish(&status->seq,&status->eq,&eq,sizeof eq);
    }
    if (act==None) return;
    if (act==Missing) { stamped("[Surround] no fresh player C2A status, skip\n"); return; }
    if (act==Report || act==Native || act==Unknown)
        stamped("[Surround] BMW C2A=%02X %02X %02X %02X %02X %02X %02X %02X\n",
                r.bytes[0],r.bytes[1],r.bytes[2],r.bytes[3],r.bytes[4],r.bytes[5],r.bytes[6],r.bytes[7]);
    if (act==Native || act==Unknown) {
        stamped("[Surround] native slot=%u channels=%02X %s\n",r.bytes[0],r.bytes[3],
               act==Native ? "already 5.1" : "unsupported template");
        return;
    }
    pthread_mutex_lock(&mx);
    bool valid=route.generation==r.generation && route.updates==r.updates;
    pthread_mutex_unlock(&mx);
    bool ok=valid && client.state()==kUp && client.deviceId()==self && client.send(m);
    ctl.queued(act,ok,now);
    if (act==Get) stamped("[Surround] C2A get attempt=%u queued=%d\n",ctl.gets,ok);
    else stamped("[Surround] C2A %s dst=%04X slot=%u channels=%02X queued=%d (not confirmation)\n",
                act==Report ? "report" : "restore",m.dst,m.data[0],m.data[3],ok);
}
#endif
}
#endif
