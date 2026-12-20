/* ROM 0x0601492E  FUN_0601492e  size=0x12 */
// @func 0x0601492E DECOMPILED
#include "sh2.h"

extern void FUN_06014928(u16 val);

void FUN_0601492e(void)
{
    FUN_06014928(0x0BE1);
    *(volatile u16 *)0x0601E434UL = 0x0BE1;
}
