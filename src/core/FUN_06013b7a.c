/* ROM 0x06013B7A  FUN_06013b7a  size=0x18 */
// @func 0x06013B7A DECOMPILED
#include "sh2.h"

#define G_0601E428 (*(u32 *)0x0601E428)

void FUN_06013b7a(const u32 *src)
{
    u32 *dst = (u32 *)(G_0601E428 + 0xB8);
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
}
