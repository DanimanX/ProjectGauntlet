/* ROM 0x06014338  FUN_06014338  size=0x2E */
// @func 0x06014338 DECOMPILED
#include "sh2.h"

extern void FUN_06016cb2(void *p, s32 val);

struct obj_14338 {
    u32 f00[7];
    s32 f1c;
    u32 f20[12];
    s32 f50;
    s32 f54;
    s32 f58;
};

void FUN_06014338(struct obj_14338 *p, s32 val)
{
    if (p->f1c == 0) {
        FUN_06016cb2(p, val);
    } else {
        p->f54 = val;
        p->f58 = 0;
    }
    p->f50 = 0;
}
