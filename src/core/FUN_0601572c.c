/* ROM 0x0601572C  FUN_0601572c  size=0x1C */
// @func 0x0601572C DECOMPILED
#include "sh2.h"

#define G_0601E858 (*(u8  *)0x0601E858)
#define G_0601E860 (*(u32 *)0x0601E860)
#define G_0601E86C (*(u32 *)0x0601E86C)

void FUN_0601572c(u8 val)
{
    *(u8 *)(G_0601E86C + G_0601E860 * ((u32)G_0601E858 + 2) + 1) = val;
}
