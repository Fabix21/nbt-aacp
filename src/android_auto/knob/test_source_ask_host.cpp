// Host test of the USB source retry in source_restore.hpp (sask): 0123 refused with 42 at session start is asked
// again while the session runs and C03 has no source; a done, another error, another source, the end of the
// session or the 120 s window stop it.
//   g++ -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_source_ask_host.cpp -o /tmp/tsa && /tmp/tsa
#include "source_restore.hpp"
#include <stdio.h>

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

// asks made from t0, polled every 500 ms, each answered 33 ms later: 42 until readyAt, then done; wanted until leaveAt
static int run(long long t0, long long readyAt, int code, long long leaveAt = 1LL << 60, long long* last = 0) {
    sask::Ask a = { 0, 0, 0 };
    long long now = t0;
    sask::asked(a, 0x0101, now);
    sask::answer(a, 0x0101, now + 33 >= readyAt, code, now + 33);
    int asks = 1;
    for (long long t = t0 + 500; t <= t0 + 130000; t += 500)
        if (sask::again(a, t, t < leaveAt)) {
            ++asks;
            now = t;
            sask::asked(a, 0x0101 + (unsigned)asks, now);
            sask::answer(a, 0x0101 + (unsigned)asks, now + 33 >= readyAt, code, now + 33);
            if (last) *last = now;
        }
    return asks;
}

int main() {
    long long last = 0;
    check("42, ready at once: one ask", run(54349, 0, 0x42) == 1);
    check("42 at start, ready after 79 s: asks again and stops when done", run(54349, 54349 + 79000, 0x42) == 24);
    check("42 every time: asks stop within 120 s", run(54349, 1LL << 60, 0x42, 1LL << 60, &last) > 30 && last <= 54349 + 120000);
    check("another error code: no second ask", run(54349, 1LL << 60, 0x06) == 1);
    check("no answer code: no second ask", run(54349, 1LL << 60, -1) == 1);
    check("the driver chose another source / the session ended: no second ask", run(54349, 1LL << 60, 0x42, 1000) == 1);
    sask::Ask idle = { 0, 0, 0 };
    sask::answer(idle, 0x0101, false, 0x42, 0);
    check("an answer with nothing pending starts nothing", !sask::again(idle, 5000, true) && idle.until == 0);
    sask::Ask other = { 0, 0, 0 };
    sask::asked(other, 0x0101, 0);
    sask::answer(other, 0x0202, false, 0x42, 100);
    check("a different handle does not consume the pending ask", other.until != 0 && other.handle == 0x0101);
    sask::cancel(other);
    check("cancel clears the pending ask", other.until == 0 && other.handle == 0);
    printf("%d of %d checks failed\n", g_fail, g_n);
    return g_fail ? 1 : 0;
}
