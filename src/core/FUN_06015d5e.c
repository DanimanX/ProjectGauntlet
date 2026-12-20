/* ROM 0x06015D5E  FUN_06015d5e  size=0x1C */
// @func 0x06015D5E DECOMPILED
#include "sh2.h"

extern u32 FUN_06015c6a(u32 a, void *dst, u32 n);

s32 FUN_06015d5e(u32 a, u32 *out_pos)
{
    s16 val;

    *out_pos = FUN_06015c6a(a, &val, 2);
    return val;
}
