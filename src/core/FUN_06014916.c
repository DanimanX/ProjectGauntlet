/* ROM 0x06014916  FUN_06014916  size=0x12 */
// @func 0x06014916 DECOMPILED
#include "sh2.h"

extern void FUN_06014928(u16 val);

void FUN_06014916(u16 mask)
{
    *(volatile u16 *)0x0601E434UL |= *(volatile u16 *)0x25890008UL;
    FUN_06014928((u16)(mask | 1));
}
