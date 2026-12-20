/* ROM 0x06017156  FUN_06017156  size=0x2E */
// @func 0x06017156 DECOMPILED
#include "sh2.h"

s32 FUN_06017156(s32 flags)
{
    if (flags & 0x40) {
        return 0x0930;
    }
    if (flags & 0x10) {
        if (flags & 0x08) {
            return 0;
        }
        return 0x0914;
    }
    if (flags & 0x08) {
        return 0x0800;
    }
    return 0x0800;
}
