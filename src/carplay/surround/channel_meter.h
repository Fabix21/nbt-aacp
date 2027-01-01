#ifndef NBT_CHANNEL_METER_H
#define NBT_CHANNEL_METER_H
#include "apac_monitor.h"
/* The A2I buffer is no longer ours after write. Keep peaks, never raw samples.
 * Published order is L R C LFE Ls Rs. A partial block can also be a pause or seek. */
struct surround_meter {
    struct surround_pcm pcm;
    uint32_t peak[8];
    uint32_t mediaPeak, navPeak, inputAt;
    unsigned isolated;
    int rendered;
};
static inline void surround_measure(struct surround_meter *m,const int16_t *samples,unsigned frames,unsigned fmt)
{
    static const unsigned slot[]={2,3,4,7,5,6,0,1};
    unsigned i,j;
    if(fmt==1) return;
    for(i=0;i<frames;i++,samples+=8) {
        for(j=0;j<8;j++) {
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
    unsigned isolated=!failed && src==0xf3 && (mode==65 || mode==66) && m->isolated;
    if(s->format!=mode || s->source!=src || s->isolated!=isolated || now-s->at>=500) {
        memset(s->peak,0,sizeof s->peak);
        memset(s->monitor,0,sizeof s->monitor);
        s->at=now;
    }
    s->isolated=isolated;
    s->format=mode;
    s->source=src;
    /* Pre-gain input peaks on buffered 00FC only. Hold these through short
     * prompt/format transitions so a browser poll can see a brief alert. */
    if(src!=0xfc || failed || m->rendered<0) {
        s->mediaPeak=s->navPeak=s->gainQ12=s->duckPct=s->speech=0;
        m->inputAt=0;
    } else {
        if(!m->inputAt || now-m->inputAt>=1000) {
            s->mediaPeak=s->navPeak=0;
            m->inputAt=now;
        }
        if(m->mediaPeak>s->mediaPeak) s->mediaPeak=m->mediaPeak;
        if(m->navPeak>s->navPeak) s->navPeak=m->navPeak;
    }
    m->mediaPeak=m->navPeak=0;
    if(!failed && mode!=1) for(j=0;j<6;j++)
        if(m->peak[j]>s->peak[j]) s->peak[j]=m->peak[j];
    if(!failed && mode!=1) for(j=0;j<2;j++)
        if(m->peak[6+j]>s->monitor[j]) s->monitor[j]=m->peak[6+j];
    memset(m->peak,0,sizeof m->peak);
    surround_publish(&out->seq,&out->pcm,s,sizeof *s);
}
#endif
