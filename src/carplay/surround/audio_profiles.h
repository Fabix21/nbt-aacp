/* Shared by CarPlay, the launcher and MOST on NBT. F3 defaults to Automatic.
 * Factory PCM, buffered negotiation and amp notification are distinct capabilities. */
#ifndef NBT_AUDIO_PROFILES_H
#define NBT_AUDIO_PROFILES_H
#include <string.h>
#define NBT_CP_REVISION "0150"
#define NBT_F3_OPTION "f3-51"
#define NBT_F3_SLOTS_OPTION "f3-slots"
#define NBT_F3_WIDE_OPTION "f3-wide"
#define NBT_F3_ENV "NBT_F3_51"
enum { NBT_F3_DEFAULT=0, NBT_F3_SURROUND=1, NBT_F3_SLOTS_ONLY=2, NBT_F3_WIDE=3 };

static inline const char *surround_f3_setting(const char *value)
{
    if (value && !strcmp(value,NBT_F3_SLOTS_OPTION)) return "2";
    if (value && !strcmp(value,NBT_F3_WIDE_OPTION)) return "3";
    return value && !strcmp(value,NBT_F3_OPTION) ? "1" : "0";
}
static inline int surround_f3_mode(const char *value)
{
    if (value && !strcmp(value,"2")) return NBT_F3_SLOTS_ONLY;
    if (value && !strcmp(value,"3")) return NBT_F3_WIDE;
    return value && !strcmp(value,"1") ? NBT_F3_SURROUND : NBT_F3_DEFAULT;
}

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
