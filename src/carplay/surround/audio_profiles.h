/* Shared by CarPlay, the launcher and MOST on NBT. F3 defaults to Automatic.
 * Factory PCM, buffered negotiation and amp notification are distinct capabilities. */
#ifndef NBT_AUDIO_PROFILES_H
#define NBT_AUDIO_PROFILES_H
#define NBT_CP_REVISION "0144"
#define NBT_F3_OPTION "f3-51"
#define NBT_F3_ENV "NBT_F3_51"

static inline int surround_eq_source(unsigned src,int f3)
{
    return src==0xfc || (src==0xf3 && f3);
}
static inline int surround_buffered(unsigned src,int f3)
{
    return surround_eq_source(src,f3) || src==0x123;
}
static inline int surround_factory(unsigned src,int f3)
{
    return surround_buffered(src,f3) || src==0x122 || src==0x27;
}
static inline unsigned surround_instance(unsigned src)
{
    return src==0xfc ? 0x40 : src==0xf3 ? 0x50 : 0;
}
#endif
