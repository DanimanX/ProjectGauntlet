/* ROM 0x06011D64  FUN_06011d64  size=0x22 */
// @func 0x06011D64 DECOMPILED
#include "sh2.h"

#define SH2_DMAOR (*(volatile u32 *)0xFFFFFFB0UL)
#define SH2_CHCR1 (*(volatile u32 *)0xFFFFFF9CUL)

void FUN_06011d64(void)
{
    s32 i;

    while ((SH2_DMAOR & 1) != 0 && (SH2_CHCR1 & 3) == 1) {
        for (i = 0; i < 16; i++) {
        }
    }
}
