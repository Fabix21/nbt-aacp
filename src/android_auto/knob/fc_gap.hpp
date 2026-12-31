// A 00FC -> empty C03 edge can precede a real source change or persist while
// the iPhone is still playing. Delay the decision, never send a Play key.
#pragma once
namespace fcgap {
enum Table { Playing, Empty, OtherMain, Interrupted };
enum Action { Keep, Defer, Open, Request, Recovered, Pause, Cancel };
struct Gap {
    bool playing;
    long long since;
    enum Phase { Idle, Waiting, Opening, Asked } phase;

    Action table(long long now, Table next, bool eligible) {
        if (phase!=Idle) {
            if (next==Empty) return Keep;
            phase=Idle;
            playing=next==Playing;
            since=now;
            return playing ? Recovered : next==OtherMain ? Pause : Cancel;
        }
        if (next==Playing) {
            if (!playing) since=now;
            playing=true;
        } else {
            const bool start=playing && eligible && next==Empty && now-since>=5000;
            playing=false;
            if (start) {
                since=now;
                phase=Waiting;
                return Defer;
            }
        }
        return Keep;
    }

    Action poll(long long now, bool eligible, bool ready) {
        if (phase==Idle) return Keep;
        if (!eligible || now<since) { phase=Idle; return Cancel; }
        if (now-since>=4500) { phase=Idle; return Pause; }
        if (phase==Waiting && now-since>=1600) { phase=Opening; return Open; }
        if (phase==Opening && ready) { phase=Asked; return Request; }
        return Keep;
    }
};
}
