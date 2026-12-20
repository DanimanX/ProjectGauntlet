/* ROM 0x060148AA  FUN_060148aa  size=0x2C */
// @func 0x060148AA DECOMPILED
#include "sh2.h"

extern void FUN_06014850(u8 *dst);
extern void FUN_060190c0(s32 cmd, void *buf);

void FUN_060148aa(void)
{
    u32 buf[2];
    u8 *p = (u8 *)buf;

    buf[0] = 0;
    buf[1] = 0;
    p[0] = 0x11;
    FUN_06014850(p + 1);
    FUN_060190c0(0, p);
}
