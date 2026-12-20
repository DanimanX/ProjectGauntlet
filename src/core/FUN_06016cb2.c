/* ROM 0x06016CB2  FUN_06016cb2  size=0x36 */
// @func 0x06016CB2 DECOMPILED
#include "sh2.h"

struct obj_16cb2 {
    u8 pad[84];
    s32 f54;
    s32 f58;
};

extern s32 FUN_06017484(struct obj_16cb2 *p, s32 max_val, s32 flag);

void FUN_06016cb2(struct obj_16cb2 *p, s32 max_val)
{
    s32 v;

    p->f54 = max_val;
    v = FUN_06017484(p, 0x7FFFFFFF, 0);
    if (v < 0) {
        v = 0;
    }
    p->f58 = (v < max_val) ? v : max_val;
}
