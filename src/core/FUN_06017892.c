/* ROM 0x06017892  FUN_06017892  size=0x28 */
// @func 0x06017892 DECOMPILED
#include "sh2.h"

extern s32 FUN_06017c60(void);

s32 FUN_06017892(s32 *obj)
{
    s32 res;

    res = FUN_06017c60();
    if (res < 0) {
        return 0;
    }
    obj[7] = res;
    return 1;
}
