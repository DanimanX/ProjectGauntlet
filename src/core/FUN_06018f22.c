/* ROM 0x06018F22  FUN_06018f22  size=0x26 */
// @func 0x06018F22 DECOMPILED
#include "sh2.h"

extern u32 FUN_0601490e(void);

s32 FUN_06018f22(u32 mask)
{
    if ((FUN_0601490e() & mask) != 0) {
        return 1;
    }
    return 0;
}
