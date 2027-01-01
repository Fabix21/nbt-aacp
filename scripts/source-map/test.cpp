// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#include <cassert>
#include <cstdio>
#include "probe.hpp"

struct Fake {
    unsigned subscribed, sent;
    Fake() : subscribed(0), sent(0) {}
    bool setNotification(unsigned id) {
        assert(id == 0x80000000u && !subscribed && !sent);
        ++subscribed;
        return true;
    }
    bool sendRequest(unsigned id, const std::vector<uint8_t>& v) {
        assert(id == 6 && subscribed && sent < 2 && v.size() == 4);
        assert(v[0] == (sent ? 0x6c : 0x88) && !v[1] && !v[2] && !v[3]);
        ++sent;
        return true;
    }
};

int main() {
    Fake c;
    Probe p;
    const unsigned id = 0x80000000u;
    uint8_t oe[] = {0x88,0,0,0,2,0,0,0,9,0,0,0,'A','u','x','I','n','O','E','1',0,1};
    uint8_t hd[] = {0x6c,0,0,0,2,0,0,0,10,0,0,0,'A','u','x','I','n','H','D','D','1',0,0,0,2,0,0,0};
    assert(!p.receive(0x200,id,oe,sizeof oe));
    p.start(c);
    p.start(c);
    assert(c.sent == 2);
    assert(!p.receive(0x200,id+1,oe,sizeof oe));
    assert(!p.receive(0x201,id,oe,sizeof oe));
    assert(!p.receive(0x200,id,NULL,99));
    assert(!p.receive(0x200,id,hd,3));
    oe[1] = 1;
    assert(!p.receive(0x200,id,oe,sizeof oe));
    oe[1] = 0;
    for (unsigned n=0; n<sizeof oe; ++n) assert(!p.receive(0x200,id,oe,n));
    oe[11]=0xff;
    assert(!p.receive(0x200,id,oe,sizeof oe));
    oe[11]=0;
    oe[14]='\n';
    assert(!p.receive(0x200,id,oe,sizeof oe));
    oe[14]='x';
    assert(!p.receive(0x200,id,hd,sizeof hd));
    assert(p.rows[1].valid && !strcmp(p.rows[1].name,"AuxInHDD1") && p.rows[1].selector==2);
    hd[24]=1;
    assert(!p.receive(0x200,id,hd,sizeof hd) && p.rows[1].selector==2);
    assert(p.receive(0x200,id,oe,sizeof oe));
    assert(!strcmp(p.rows[0].name,"AuxInOE1") && p.rows[0].selector==1);
    Mapping m = {};
    hd[4]=3;
    assert(!m.decode(hd,sizeof hd));
    hd[4]=1;
    assert(m.decode(hd,11) && m.kind==1 && m.most[0]==10);
    hd[4]=0;
    assert(m.decode(hd,8) && m.kind==0);
    assert(!m.decode(hd,9));
    puts("Source mapping checks passed");
}
