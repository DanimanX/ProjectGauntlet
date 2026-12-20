/* ROM 0x06013792  FUN_06013792  size=0x2A */
// @func 0x06013792 DECOMPILED
#include "sh2.h"

extern s32 FUN_06016f50(void *sub);

s32 FUN_06013792(u8 *obj)
{
    u8 *sub = obj + 12;

    if (*(s32 *)(sub + 28) == 0) {
        if (FUN_06016f50(sub) == 2) {
            *(s32 *)(obj + 8) = 1;
        }
    }
    return *(s32 *)(obj + 8);
}
