/* ROM 0x0601206E  FUN_0601206e  size=0x20 */
// @func 0x0601206E DECOMPILED
#include "sh2.h"

void FUN_0601206e(void)
{
    s32 i;
    s32 count = 0;

    while (*(volatile u32 *)(0x0601E408UL | 0x20000000UL) != 0) {
        for (i = 0; i < 16; i++) {
            count++;
        }
    }
    *(volatile s32 *)0x0601E404UL = count;
}
