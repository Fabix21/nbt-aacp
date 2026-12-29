// source_restore.hpp - "Restore audio source": ask again while the source master answers "not available".
//
// mmsa-tech's F25 X3 (valinet/nbt-aacp discussion 64, 2026-12-14, .48): CarPlay ended at 1266.2, the restore to the
// iPhone's Bluetooth audio (C7) went out 5 s later (1272.710) and 100E answered ErrorAck 42, not available (1272.735);
// the phone's Bluetooth was back at 1274.9. Asked once, the source stayed on CarPlay's. Now a 42 asks again 2 s later,
// while the session stays over and our source still plays, until 20 s after the first ask.
#pragma once

namespace srest {

const long long kAgainMs = 2000, kForMs = 20000;
struct Restore { int to; long long until, next; };   // to -1: nothing pending

inline void start(Restore& r, int source, long long now) { r.to = source; r.until = now + kForMs; r.next = 0; }

// 100E's answer to a build while a restore is pending: done, or ErrorAck with its code (-1 none)
inline void answer(Restore& r, bool done, int code, long long now) {
    if (r.to < 0) return;
    if (!done && code == 0x42 && now + kAgainMs <= r.until) r.next = now + kAgainMs;
    else r.to = -1;
}

// whether to ask again now; ours: the session is still over and our source still plays
inline bool again(Restore& r, long long now, bool ours) {
    if (r.to < 0 || !r.next || now < r.next) return false;
    r.next = 0;
    if (!ours) { r.to = -1; return false; }
    return true;
}

}

// A switch to one of our USB sources (0123/0122) can be refused with ErrorAck 0x42 while the USB media source is
// not ready yet (car 2026-12-28, 0132 slot B: the session-start request at 54.349 got 42; 0123 was in C03 at
// 133.026 and A2I reopened at 133.043). Ask again, less often and for longer than a "Restore audio source": the
// USB stick may still be scanned, and there is no source the driver chose in between while C03 is empty.
namespace sask {

const long long kAgainMs = 3000, kForMs = 120000;
struct Ask { unsigned handle; long long until, next; };   // handle 0: no answer pending

inline void asked(Ask& a, unsigned handle, long long now) {
    if (!a.until) a.until = now + kForMs;
    a.handle = handle;
    a.next = 0;
}

// 100E's answer to our build: done, or ErrorAck with its code (-1 none). Other codes and a done end the retries.
inline void answer(Ask& a, unsigned handle, bool done, int code, long long now) {
    if (!a.handle || handle != a.handle) return;
    a.handle = 0;
    if (!done && code == 0x42 && now + kAgainMs <= a.until) a.next = now + kAgainMs;
    else a.until = 0;
}

// whether to ask again now; wanted: the session still runs and C03 has no source (not another source the driver chose)
inline bool again(Ask& a, long long now, bool wanted) {
    if (!a.until || !a.next || now < a.next) return false;
    a.next = 0;
    if (!wanted || now > a.until) { a.until = 0; return false; }
    return true;
}

inline void cancel(Ask& a) { a.handle = 0; a.until = 0; a.next = 0; }

}  // namespace sask
