/* ROM 0x06016A78  FUN_06016a78  size=0x26 */
// @func 0x06016A78 DECOMPILED
#include "sh2.h"

void FUN_06016a78(s32 count, u8 *dst, u32 *val)
{
    u8 buf[4];
    s32 i;

    if (count > 0) {
        *(u32 *)buf = *val;
        for (i = 0; i < count; i++) {
            dst[i] = buf[i];
        }
    }
}
