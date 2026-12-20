/* ROM 0x06015D42  FUN_06015d42  size=0x1C */
// @func 0x06015D42 DECOMPILED
#include "sh2.h"

extern u32 FUN_06015c6a(u32 a, void *dst, u32 n);

s32 FUN_06015d42(u32 a, u32 *out_pos)
{
    s8 val;

    *out_pos = FUN_06015c6a(a, &val, 1);
    return val;
}
