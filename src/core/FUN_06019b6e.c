/* ROM 0x06019B6E  FUN_06019b6e  size=0x12 */
// @func 0x06019B6E DECOMPILED
#include "sh2.h"

void FUN_06019b6e(u32 idx)
{
    *(volatile u32 *)(idx * 16 - 116) |= 1;
}
