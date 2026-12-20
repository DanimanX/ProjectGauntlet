/* ROM 0x06017FD0  FUN_06017fd0  size=0x1E */
// @func 0x06017FD0 DECOMPILED
#include "sh2.h"

#define G_0601E8EC (*(u8 **)0x0601E8ECUL)

s32 FUN_06017fd0(s32 arg)
{
    u8 *p = G_0601E8EC;

    if (*(s32 *)(p + 0x338) != 0 && *(s32 *)(p + 0x33C) == arg) {
        return 0;
    }
    return 1;
}
