/* SPDX-License-Identifier: GPL-3.0-only
 * Local 00FC experiment. The player supplies status, the ENET command owns
 * the trial. Aligned 32-bit words shared on NBT x86. Times are monotonic ms.
 * The offline replay substitutes the I/O adapters below. */
#ifndef CP103_FC_LAYOUT_H
#define CP103_FC_LAYOUT_H
#include <stdint.h>

struct fc_live {
    volatile uint32_t pid, generation, format, rendered_ms, blocks, busy;
    volatile uint32_t active[6]; /* accepted blocks with L R C Ls Rs LFE signal */
    volatile uint32_t stereo_until, stereo_writes, return_writes;
};
static int fc_read(void);
static int fc_write(uint16_t value);
static int fc_route(void);
static int fc_cancelled(void);
static uint32_t fc_now(void);
static void fc_wait(unsigned ms);
static void fc_note(const char *fmt, ...);

static int fc_apac(unsigned fmt) { return fmt == 65 || fmt == 66; }

/* Called only for factory writes on the 00FC media output. A lost controller
 * cannot leave stereo latched. Deadline comparisons handle uint32_t wrap. */
static int fc_stereo(struct fc_live *p, uint32_t now, unsigned format)
{
    uint32_t end = p->stereo_until;
    return p->busy && end && fc_apac(format) && end-now > 0 && end-now <= 200;
}

static int fc_fresh(struct fc_live *p, uint32_t gen)
{
    uint32_t rendered = p->rendered_ms;
    return !fc_cancelled() && p->generation == gen && fc_apac(p->format) &&
           fc_now()-rendered < 350 && fc_route();
}

static int fc_restore(struct fc_live *p, uint32_t gen)
{
    int v = fc_read();
    if (v == 1) { fc_note("RESTORE already 0x0001"); return 0; }
    if (v != 12 || p->generation != gen || !fc_route()) {
        fc_note("RESTORE skipped: owner or value changed / unreadable (%d)",v);
        return 1;
    }
    int n = fc_write(1);
    v = fc_read();
    fc_note("RESTORE bytes=%d readback=%d (expected 1)",n,v);
    return n != 2 || v != 1;
}

static int fc_experiment(struct fc_live *p, int refresh)
{
    uint32_t gen = p->generation, t = fc_now(), before[6], blocks = p->blocks;
    uint32_t stereo = p->stereo_writes, normal = p->return_writes;
    unsigned i;
    int original, last, changed = 0, rc = 0;
    for (i=0;i<6;i++) before[i] = p->active[i];
    original = last = fc_read();
    fc_note("BASE 5s source=00FC format=%u AUDIO_CHANNEL_0=%d (-1=unavailable)",p->format,original);
    if (!refresh && original != 1 && original != 12) {
        fc_note("STOP unknown baseline, no write. A2I mode does not require register access.");
        return 2;
    }
    /* Reject a reused or stale heartbeat, an unstable baseline, or a call.
     * Sample the named device at 4 Hz, independently of the audio pump. */
    while (fc_now()-t < 5000) {
        if (!fc_fresh(p,gen)) {
            fc_note("STOP need active 00FC and continuous APAC (format=%u, age=%u ms)",p->format,fc_now()-p->rendered_ms);
            return 2;
        }
        fc_wait(250);
        last = fc_read();
        if (!refresh && last != original) {
            fc_note("STOP baseline changed %d -> %d, no write",original,last);
            return 2;
        }
    }
    if (blocks == p->blocks || !fc_fresh(p,gen)) {
        fc_note("STOP no fresh multichannel output"); return 2;
    }
    if (refresh) {
        fc_note("A2I request 200ms stereo, then normal factory multichannel");
        p->stereo_until = fc_now()+200;
    } else if (original == 12) {
        fc_note("ALREADY 0x000C, monitoring only. No register write.");
    } else {
        /* No generic register setter. Only the exact transition tested here. */
        if (fc_read()!=1 || !fc_fresh(p,gen)) { fc_note("STOP final guard"); return 2; }
        int n = fc_write(12);
        changed = n > 0;
        last = fc_read();
        fc_note("DIRECT 1 -> 12 bytes=%d readback=%d",n,last);
        if (n != 2 || last != 12) { rc=3; goto finish; }
    }
    t=fc_now();
    fc_note("LISTEN now. Test window %u s",refresh || !changed ? 10u : 30u);
    while (fc_now()-t < (refresh || !changed ? 10000u : 30000u)) {
        int value;
        if (!fc_fresh(p,gen)) { fc_note("STOP source, APAC, call or session changed"); rc=4; break; }
        fc_wait(100);
        value=fc_read();
        if (value!=last) {
            fc_note("t=%u ms register=%d",fc_now()-t,value);
            last=value;
            if (!refresh) {
                /* Do not fight the router or restore over another writer. */
                if (value>=0) changed=0;
                fc_note("STOP register changed or unreadable"); rc=5; break;
            }
        }
    }
finish:
    if (changed && fc_restore(p,gen)) rc=6;
    if (refresh) {
        p->stereo_until=0;
        fc_note("A2I accepted stereo=%u back-to-multichannel=%u readback=%d",
                p->stereo_writes-stereo,p->return_writes-normal,last);
        if (p->stereo_writes==stereo || p->return_writes==normal) rc=7;
    }
    fc_note("PCM blocks L=%u R=%u C=%u Ls=%u Rs=%u LFE=%u",
            p->active[0]-before[0],p->active[1]-before[1],p->active[2]-before[2],
            p->active[3]-before[3],p->active[4]-before[4],p->active[5]-before[5]);
    return rc;
}
#endif
