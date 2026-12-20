/* ROM 0x06017B2E  FUN_06017b2e  size=0x32 */
// @func 0x06017B2E DECOMPILED
#include "sh2.h"

struct st_17b2e {
    u8 pad[24];
    u8 flags[24];
};

#define G_0601E8EC (*(struct st_17b2e **)0x0601E8EC)

s32 FUN_06017b2e(s32 *out)
{
    s32 i;

    for (i = 0; i < 24; i++) {
        if (G_0601E8EC->flags[i] == 0) {
            G_0601E8EC->flags[i] = 1;
            *out = i;
            return 0;
        }
    }
    *out = -1;
    return -3;
}
