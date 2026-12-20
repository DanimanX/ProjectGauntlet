/* ROM 0x06015E0A  FUN_06015e0a  size=0x1C */
// @func 0x06015E0A DECOMPILED
#include "sh2.h"

extern u32 FUN_06015c6a(u32 a, void *dst, u32 n);

s32 FUN_06015e0a(u32 a, u32 *out_pos)
{
    s32 val;

    *out_pos = FUN_06015c6a(a, &val, 4);
    return val;
}
