/* ROM 0x06019008  FUN_06019008  size=0x1C */
// @func 0x06019008 DECOMPILED
#include "sh2.h"

extern u32 FUN_0601490e(void);

s32 FUN_06019008(void)
{
    if ((FUN_0601490e() & 0x0400) != 0) {
        return 1;
    }
    return 0;
}
