/* ROM 0x06014940  FUN_06014940  size=0xA */
// @func 0x06014940 DECOMPILED
#include "sh2.h"

void FUN_06014940(u16 mask)
{
    *(volatile u16 *)0x0601E434UL |= mask;
}
