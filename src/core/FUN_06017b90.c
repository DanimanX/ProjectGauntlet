/* ROM 0x06017B90  FUN_06017b90  size=0x2A */
// @func 0x06017B90 DECOMPILED
#include "sh2.h"

#define G_0601E8EC (*(s8 **)0x0601E8ECUL)

s32 FUN_06017b90(s32 *out_idx)
{
    s32 i;

    for (i = 0; i < 24; i++) {
        if (G_0601E8EC[i] == 0) {
            G_0601E8EC[i] = 1;
            *out_idx = i;
            return 0;
        }
    }
    *out_idx = -1;
    return -4;
}
