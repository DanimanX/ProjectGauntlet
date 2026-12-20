/* ROM 0x06016AD4  FUN_06016ad4  size=0x28 */
// @func 0x06016AD4 DECOMPILED
#include "sh2.h"

struct Slot_06016ad4 {
    s32 f0;
    s32 f4;
    s32 f8;
    s32 fC;
    s32 active;
};

#define G_0601E428 (*(u8 **)0x0601E428UL)

void *FUN_06016ad4(s32 *src, s32 val)
{
    struct Slot_06016ad4 *slot = (struct Slot_06016ad4 *)(G_0601E428 + 0x44C);

    if (slot->active != 0) {
        return 0;
    }
    slot->f0 = src[0] + src[2];
    slot->f4 = 1;
    slot->f8 = val;
    slot->active = 1;
    return slot;
}
