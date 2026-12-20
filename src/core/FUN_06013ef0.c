/* ROM 0x06013EF0  FUN_06013ef0  size=0x34 */
// @func 0x06013EF0 DECOMPILED
#include "sh2.h"

extern s32 FUN_06013eac(s32 target);

struct sub_13ef0 {
    s32 arr[24];
    s32 count;
};

struct st_13ef0 {
    s32 pad[13];
    struct sub_13ef0 sub;
};

#define G_0601E428 (*(struct st_13ef0 **)0x0601E428)

void FUN_06013ef0(s32 val)
{
    if (FUN_06013eac(val) == -1) {
        struct sub_13ef0 *sub = &G_0601E428->sub;
        sub->arr[sub->count] = val;
        sub->count++;
    }
}
