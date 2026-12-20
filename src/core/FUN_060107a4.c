/* ROM 0x060107A4  FUN_060107a4  size=0x1A */
// @func 0x060107A4 DECOMPILED
#include "sh2.h"

s32 FUN_060107a4(s8 *data, u32 len)
{
    s32 acc = 0;

    while (len > 0) {
        len--;
        acc ^= *data++;
    }
    return acc;
}
