/* ROM 0x06017C90  FUN_06017c90  size=0x22 */
// @func 0x06017C90 DECOMPILED
#include "sh2.h"

#define G_0601E8EC (*(u8 **)0x0601E8ECUL)

s32 FUN_06017c90(s32 id)
{
    u8 *p = G_0601E8EC;

    if (*(s32 *)(p + 0x30) == 0) {
        return -7;
    }
    if (*(s32 *)(p + 0x38) != id) {
        return -9;
    }
    *(s32 *)(p + 0x30) = 0;
    return 0;
}
