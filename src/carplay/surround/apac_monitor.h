/* A single aligned word in shared RAM on NBT x86. No file I/O or MOST in the mixer. */
#ifndef FC_APAC_LIVE_H
#define FC_APAC_LIVE_H
#include <stdint.h>
#include "audio_profiles.h"
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#ifdef CP103_OFFLINE
#define FC_APAC_NAME "/nbt-surround-apac-replay"
#else
#define FC_APAC_NAME "/nbt-surround-apac"
#endif
struct fc_apac_live { volatile uint32_t last; };
static struct fc_apac_live *fc_apac_map(int create)
{
    struct stat st;
    int fd;
    void *p=MAP_FAILED;
    if (create) shm_unlink(FC_APAC_NAME);
    fd=shm_open(FC_APAC_NAME,create ? (O_CREAT|O_EXCL|O_RDWR) : O_RDONLY,0600);
    if (fd<0) return NULL;
    if ((!create || ftruncate(fd,sizeof(struct fc_apac_live))==0) &&
        !fstat(fd,&st) && st.st_size==(off_t)sizeof(struct fc_apac_live))
        p=mmap(NULL,sizeof(struct fc_apac_live),create ? (PROT_READ|PROT_WRITE) : PROT_READ,MAP_SHARED,fd,0);
    close(fd);
    if (p==MAP_FAILED && create) shm_unlink(FC_APAC_NAME);
    return p==MAP_FAILED ? NULL : (struct fc_apac_live *)p;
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
