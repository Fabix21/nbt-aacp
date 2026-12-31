#ifndef NBT_CHANNEL_METER_H
#define NBT_CHANNEL_METER_H
#include "apac_monitor.h"
/* The A2I buffer is no longer ours after write. Keep six peaks, never raw samples.
 * Published order is L R C LFE Ls Rs. A partial block can also be a pause or seek. */
struct surround_meter {
    struct surround_pcm pcm;
    uint32_t peak[6];
    int rendered;
};
static inline void surround_measure(struct surround_meter *m,const int16_t *samples,unsigned frames,unsigned fmt)
{
    static const unsigned slot[]={2,3,4,7,5,6};
    unsigned i,j;
    if(fmt==1) return;
    for(i=0;i<frames;i++,samples+=8) {
        for(j=0;j<6;j++) {
            int v=samples[slot[j]];
            unsigned a=(unsigned)(v<0 ? -v : v);
            if(a>m->peak[j]) m->peak[j]=a;
        }
    }
}
static inline void surround_block(struct surround_meter *m,struct fc_apac_live *out,
    uint32_t now,unsigned src,unsigned fmt,unsigned frames,int failed)
{
    struct surround_pcm *s=&m->pcm;
    unsigned j;
    /* Distinguish realtime stereo from a temporarily empty buffered block. */
    unsigned mode=failed ? 0 : m->rendered<0 ? 100 : fmt;
    if(failed) ++s->errors;
    else {
        ++s->blocks;
        if(m->rendered>=0 && (unsigned)m->rendered<frames) ++s->partial;
    }
    if(s->format!=mode || now-s->at>=500) {
        memset(s->peak,0,sizeof s->peak);
        s->at=now;
    }
    s->format=mode;
    s->source=src;
    if(!failed && mode!=1) for(j=0;j<6;j++)
        if(m->peak[j]>s->peak[j]) s->peak[j]=m->peak[j];
    memset(m->peak,0,sizeof m->peak);
    surround_publish(&out->seq,&out->pcm,s,sizeof *s);
}
#endif
