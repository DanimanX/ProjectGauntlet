/* ROM 0x06014AA8  FUN_06014aa8  size=0x30 */
// @func 0x06014AA8 DECOMPILED
#include "sh2.h"

#define CDC_HIRQ (*(volatile u16 *)0x25890008)

s32 FUN_06014aa8(u32 mask, u32 *out)
{
    s32 i;
    u32 val;

    for (i = 0; i < 0x00240000; i++) {
        val = CDC_HIRQ;
        if (val & mask) {
            *out = val;
            return 0;
        }
    }
    return -3;
}
