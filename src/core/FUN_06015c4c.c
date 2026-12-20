/* ROM 0x06015C4C  FUN_06015c4c  size=0x1E */
// @func 0x06015C4C DECOMPILED
#include "sh2.h"

#define G_0601E428 (*(u32 *)0x0601E428)

void FUN_06015c4c(u32 *out, u8 *src)
{
    u8 *sub = src + 12;

    out[0] = (u32)src;
    out[1] = G_0601E428 + 0x0460;
    out[2] = (u32)-1;
    out[4] = *(u32 *)(sub + 20);
    out[3] = 0;
}
