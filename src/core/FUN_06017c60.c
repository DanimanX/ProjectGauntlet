/* ROM 0x06017C60  FUN_06017c60  size=0x30 */
// @func 0x06017C60 DECOMPILED
#include "sh2.h"

struct st_17c60 {
    u8 pad[48];
    s32 busy;
    s32 f34;
    s32 count;
};

#define G_0601E8EC (*(struct st_17c60 **)0x0601E8EC)

s32 FUN_06017c60(void)
{
    if (G_0601E8EC->busy == 1) {
        return -5;
    }
    G_0601E8EC->busy = 1;
    G_0601E8EC->count++;
    if (G_0601E8EC->count < 0) {
        G_0601E8EC->count = 0;
    }
    return G_0601E8EC->count;
}
