/* ROM 0x06011C3C  FUN_06011c3c  size=0x18 */
// @func 0x06011C3C MATCHING
#include "sh2.h"

u8 *FUN_06011c3c(u8 *dst, u32 val, u32 count)
{
    u8 *p = dst;
    u32 i;

    for (i = 0; i < count; i++) {
        *p++ = (u8)val;
    }
    return dst;
}
