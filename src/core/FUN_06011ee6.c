/* ROM 0x06011EE6  FUN_06011ee6  size=0x20 */
// @func 0x06011EE6 DECOMPILED
#include "sh2.h"

void FUN_06011ee6(void)
{
    s32 i;
    s32 count = 0;

    while (*(volatile u32 *)(0x0601E3F8UL | 0x20000000UL) != 0) {
        for (i = 0; i < 16; i++) {
            count++;
        }
    }
    *(volatile s32 *)0x0601E3F4UL = count;
}
