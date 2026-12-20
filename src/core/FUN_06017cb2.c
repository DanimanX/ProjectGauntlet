/* ROM 0x06017CB2  FUN_06017cb2  size=0x1E */
// @func 0x06017CB2 DECOMPILED
#include "sh2.h"

#define G_0601E8EC (*(u32 **)0x0601E8EC)

s32 FUN_06017cb2(u32 val)
{
    u32 *p = G_0601E8EC;

    if (p[12] == 0) {
        return 0;
    }
    if (p[14] == val) {
        return 1;
    }
    return 0;
}
