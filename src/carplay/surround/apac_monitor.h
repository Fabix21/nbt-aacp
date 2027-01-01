/* NBT x86. One writer per mapping. The real-time loop only touches mapped RAM.
 * Readers use bounded retries with aligned 32-bit sequence counters and x86 TSO. */
#ifndef NBT_APAC_MONITOR_H
#define NBT_APAC_MONITOR_H
#include "audio_profiles.h"
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#ifdef CP103_OFFLINE
#define FC_APAC_NAME "/nbt-surround-apac-replay"
#else
#define FC_APAC_NAME "/nbt-surround-apac"
#endif
#define EQ_STATUS_NAME FC_APAC_NAME "-eq"
struct surround_pcm {
    uint32_t at, source, format, peak[6], blocks, partial, errors;
    uint32_t monitor[2], isolated;
    uint32_t mediaPeak, navPeak, gainQ12, duckPct, speech;
};
struct surround_eq {
    uint32_t at, source, amp, player, playing, apac, nativeCC, queued, rejected, hdd, oe;
    uint32_t bmwKind, bmwSrc, bmwLayout, bmwAgeMs, txSrc, bmwToAmp;
};
struct fc_apac_live {
    volatile uint32_t last, seq;
    struct surround_pcm pcm;
};
struct surround_eq_live {
    volatile uint32_t seq;
    struct surround_eq eq;
};
static inline void *surround_map(const char *name,int create,size_t size)
{
    struct stat st;
    int fd;
    void *p=MAP_FAILED;
    if (create) shm_unlink(name);
    fd=shm_open(name,create ? (O_CREAT|O_EXCL|O_RDWR) : O_RDONLY,0600);
    if (fd<0) return NULL;
    if ((!create || ftruncate(fd,size)==0) && !fstat(fd,&st) && st.st_size==(off_t)size)
        p=mmap(NULL,size,create ? (PROT_READ|PROT_WRITE) : PROT_READ,MAP_SHARED,fd,0);
    close(fd);
    if (p==MAP_FAILED && create) shm_unlink(name);
    return p==MAP_FAILED ? NULL : p;
}
static inline struct fc_apac_live *fc_apac_map(int create)
{
    return (struct fc_apac_live*)surround_map(FC_APAC_NAME,create,sizeof(struct fc_apac_live));
}
static inline struct surround_eq_live *surround_eq_map(int create)
{
    return (struct surround_eq_live*)surround_map(EQ_STATUS_NAME,create,sizeof(struct surround_eq_live));
}
static inline void surround_barrier(void) { __asm__ __volatile__("" ::: "memory"); }
static inline void surround_publish(volatile uint32_t *seq,void *dst,const void *src,size_t size)
{
    ++*seq; surround_barrier();
    memcpy(dst,src,size);
    surround_barrier(); ++*seq;
}
static inline int surround_read(const volatile uint32_t *seq,void *dst,const void *src,size_t size)
{
    unsigned i;
    for(i=0;i<3;i++) {
        uint32_t before=*seq;
        if(!before || (before&1)) continue;
        surround_barrier(); memcpy(dst,src,size); surround_barrier();
        if(before==*seq) return 1;
    }
    return 0;
}
static inline void fc_apac_delivered(struct fc_apac_live *p,unsigned format,uint32_t now)
{
    if (format==65 || format==66) p->last=now;
    else if (format) p->last=0; /* speech, AAC. Missing data ages out independently. */
}
static inline int fc_apac_fresh(uint32_t now,uint32_t last)
{
    return last && (uint32_t)(now-last)<600;
}
#endif
