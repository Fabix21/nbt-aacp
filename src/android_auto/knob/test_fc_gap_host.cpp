#include "fc_gap.hpp"
#include <cassert>
#include <cstdio>

int main() {
    using namespace fcgap;
    Gap g = {};
    // Recorded 00FC loss on 0142. C03 emptied at 355.890 and stayed empty
    // through the subsequent manual restart. No HID pause on the first edge.
    assert(g.table(96048, Playing, false)==Keep);
    assert(g.table(355890, Empty, true)==Defer);
    assert(g.table(355911, Empty, true)==Keep);
    assert(g.poll(356890,true,true)==Keep);
    assert(g.poll(357490,true,false)==Open);
    assert(g.poll(357550,true,false)==Keep);
    assert(g.poll(357650,true,true)==Request);
    assert(g.poll(358650,true,true)==Keep);
    assert(g.table(358700, Playing, true)==Recovered);
    assert(g.poll(366000,true,true)==Keep);
    // Radio followed an empty table after 685 ms in the same log.
    assert(g.table(361000, Empty, true)==Keep); // short lived FC, ordinary pause
    g.table(370000,Playing,true);
    assert(g.table(390000,Empty,true)==Defer);
    assert(g.table(390685,OtherMain,true)==Pause);
    assert(g.poll(392000,true,true)==Keep);
    assert(g.table(392100,OtherMain,true)==Keep);
    // Repeated FC notifications do not restart the stability timer.
    g.table(410000,Playing,true);
    g.table(420000,Playing,true);
    assert(g.table(420005,Empty,true)==Defer);
    assert(g.table(420006,Playing,true)==Recovered);
    assert(g.poll(423000,true,true)==Keep);
    // No false positive for a call, a muted entry, or a stale phone state.
    g.table(430000,Interrupted,true);
    assert(g.table(435000,Empty,true)==Keep);
    g.table(440000,Playing,true);
    assert(g.table(460000,Empty,false)==Keep);
    assert(g.table(465000,Empty,true)==Keep);
    for (int step=0;step<3;++step) {
        Gap h={};
        h.table(0,Playing,true);
        assert(h.table(10000,Empty,true)==Defer);
        if (step>=1) assert(h.poll(11600,true,false)==Open);
        if (step>=2) assert(h.poll(11650,true,true)==Request);
        // Manual pause, call, Siri, session end or link loss at any stage.
        Gap cancelled=h;
        assert(cancelled.poll(11700,false,true)==Cancel);
        assert(cancelled.poll(12500,true,true)==Keep);
        Gap interrupted=h;
        assert(interrupted.table(11700,Interrupted,true)==Cancel);
        assert(interrupted.poll(12500,true,true)==Keep);
        Gap radio=h;
        assert(radio.table(11700,OtherMain,true)==Pause);
        assert(radio.poll(12500,true,true)==Keep);
        // Neither a late device-open nor an unanswered request can loop.
        assert(h.poll(16000,true,true)==Pause);
        assert(h.poll(18000,true,true)==Keep);
    }
    puts("00FC: recorded empty table, radio, return, cancellation and timeout OK");
}
