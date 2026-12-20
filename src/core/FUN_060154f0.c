/* ROM 0x060154F0  FUN_060154f0  size=0x18 */
// @func 0x060154F0 DECOMPILED
#include "sh2.h"

#define G_0601E856 (*(u16 *)0x0601E856)
#define G_0601E860 (*(s32 *)0x0601E860)
#define G_0601E8BC (*(u8  *)0x0601E8BC)

void FUN_060154f0(void)
{
    if (G_0601E860 >= (s32)(u32)G_0601E856) {
        G_0601E8BC = 1;
    }
}
