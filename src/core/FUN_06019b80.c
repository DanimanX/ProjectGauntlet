/* ROM 0x06019B80  FUN_06019b80  size=0x12 */
// @func 0x06019B80 DECOMPILED
#include "sh2.h"

void FUN_06019b80(u32 idx)
{
    *(u32 *)(idx * 16 - 116) &= ~1;
}
