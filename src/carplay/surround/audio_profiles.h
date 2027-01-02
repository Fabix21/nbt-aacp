/* Shared by CarPlay, the launcher and MOST on NBT. F3 defaults to Automatic.
 * Factory PCM, buffered negotiation and amp notification are distinct capabilities. */
#ifndef NBT_AUDIO_PROFILES_H
#define NBT_AUDIO_PROFILES_H
#include <string.h>
#define NBT_CP_REVISION "0150"
/* Only Music Collection supports the CarPlay multichannel profile. */
static inline int surround_eq_source(unsigned src,int unused) { (void)unused; return src==0xfc; }
static inline int surround_buffered(unsigned src,int unused) { (void)unused; return src==0xfc; }
static inline int surround_factory(unsigned src,int unused) { (void)unused; return src==0xfc; }
static inline unsigned surround_instance(unsigned src)
{
    return src==0xfc ? 0x40 : 0;
}
#endif
