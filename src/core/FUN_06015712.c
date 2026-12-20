/* ROM 0x06015712  FUN_06015712  size=0x1A */
// @func 0x06015712 DECOMPILED
#include "sh2.h"

#define G_0601E858 (*(u8  *)0x0601E858)
#define G_0601E860 (*(u32 *)0x0601E860)
#define G_0601E86C (*(u32 *)0x0601E86C)

void FUN_06015712(u8 val)
{
    *(u8 *)(G_0601E86C + G_0601E860 * ((u32)G_0601E858 + 2)) = val;
}
