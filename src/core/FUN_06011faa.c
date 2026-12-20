/* ROM 0x06011FAA  FUN_06011faa  size=0x20 */
// @func 0x06011FAA DECOMPILED
#include "sh2.h"

void FUN_06011faa(void)
{
    s32 i;
    s32 count = 0;

    while (*(volatile u32 *)(0x0601E400UL | 0x20000000UL) != 0) {
        for (i = 0; i < 16; i++) {
            count++;
        }
    }
    *(volatile s32 *)0x0601E3FCUL = count;
}
