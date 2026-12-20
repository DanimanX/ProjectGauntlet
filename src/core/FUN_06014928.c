/* ROM 0x06014928  FUN_06014928  size=0x6 */
// @func 0x06014928 DECOMPILED
#include "sh2.h"

void FUN_06014928(u16 val)
{
    *(volatile u16 *)0x25890008UL = val;
}
