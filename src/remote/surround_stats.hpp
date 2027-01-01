#ifndef NBT_SURROUND_STATS_HPP
#define NBT_SURROUND_STATS_HPP
#include "../carplay/surround/apac_monitor.h"
#include <stdio.h>
#include <string>
namespace surround_stats {
// Open read-only per statistics sample. This tolerates CarPlay and knob restarts.
static inline bool recent(unsigned now,unsigned at) {
    return at && (now-at<1600 || at-now<50);
}
static inline std::string json(unsigned now) {
    surround_pcm p={};
    surround_eq e={};
    fc_apac_live *a=fc_apac_map(0);
    if(a) {
        if(!surround_read(&a->seq,&p,&a->pcm,sizeof p) || !recent(now,p.at)) p=surround_pcm();
        munmap(a,sizeof *a);
    }
    surround_eq_live *b=surround_eq_map(0);
    if(b) {
        if(!surround_read(&b->seq,&e,&b->eq,sizeof e) || !recent(now,e.at) ||
           (p.source && p.source!=e.source)) e=surround_eq();
        munmap(b,sizeof *b);
    }
    if(!p.source && !e.source) return "null";
    char out[768];
    int n=snprintf(out,sizeof out,
        "{\"source\":\"%04X\",\"format\":%u,\"peak\":[%u,%u,%u,%u,%u,%u],\"blocks\":%u,"
        "\"monitor\":[%u,%u],\"isolated\":%u,"
        "\"mediaPeak\":%u,\"navPeak\":%u,\"gainQ12\":%u,\"duckPct\":%u,\"speech\":%u,"
        "\"partial\":%u,\"errors\":%u,\"amp\":\"%04X\",\"player\":\"%04X\","
        "\"playing\":%u,\"apac\":%u,\"nativeCC\":%u,\"queued\":%u,\"rejected\":%u,\"hdd\":\"%04X\",\"oe\":\"%04X\","
        "\"bmwKind\":%u,\"bmwSrc\":%u,\"bmwLayout\":%u,\"bmwAgeMs\":%u,\"txSrc\":%u,\"bmwToAmp\":%u}",
        p.source?p.source:e.source,p.format,p.peak[0],p.peak[1],p.peak[2],p.peak[3],p.peak[4],p.peak[5],
        p.blocks,p.monitor[0],p.monitor[1],p.isolated,p.mediaPeak,p.navPeak,p.gainQ12,p.duckPct,p.speech,
        p.partial,p.errors,e.amp,e.player,e.playing,e.apac,e.nativeCC,e.queued,e.rejected,e.hdd,e.oe,
        e.bmwKind,e.bmwSrc,e.bmwLayout,e.bmwAgeMs,e.txSrc,e.bmwToAmp);
    return n>0 && (size_t)n<sizeof out ? out : "null";
}
}
#endif
