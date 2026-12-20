/* ROM 0x060161D6  FUN_060161d6  size=0x1C */
// @func 0x060161D6 DECOMPILED
#include "sh2.h"

void FUN_060161d6(u8 *dst, const u8 *src)
{
    *(u32 *)dst = *(const u32 *)src;
    *(u32 *)(dst + 4) = *(const u32 *)(src + 4);
    dst[10] = src[25];
    dst[11] = src[9];
    dst[8] = src[10];
    dst[9] = src[11];
}
