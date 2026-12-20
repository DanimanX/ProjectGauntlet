/* ROM 0x06013EAC  FUN_06013eac  size=0x30 */
// @func 0x06013EAC DECOMPILED
#include "sh2.h"

struct sub_13eac {
    s32 arr[24];
    s32 count;
};

struct state_13eac {
    s32 pad[13];
    struct sub_13eac sub;
};

#define G_0601E428 (*(struct state_13eac **)0x0601E428)

s32 FUN_06013eac(s32 target)
{
    struct sub_13eac *sub = &G_0601E428->sub;
    s32 i;

    for (i = 0; i < sub->count; i++) {
        if (sub->arr[i] == target) {
            break;
        }
    }
    if (i == sub->count) {
        i = -1;
    }
    return i;
}
