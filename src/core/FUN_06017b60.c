/* ROM 0x06017B60  FUN_06017b60  size=0x30 */
// @func 0x06017B60 DECOMPILED
#include "sh2.h"

struct st_17b60 {
    u8 pad[24];
    u8 flags[24];
};

#define G_0601E8EC (*(struct st_17b60 **)0x0601E8EC)

s32 FUN_06017b60(s32 idx)
{
    if (idx < 0 || idx >= 24) {
        return -6;
    }
    if (G_0601E8EC->flags[idx] != 1) {
        return -7;
    }
    G_0601E8EC->flags[idx] = 0;
    return 0;
}
