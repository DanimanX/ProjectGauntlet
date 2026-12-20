/* ROM 0x06019690  FUN_06019690  size=0x2A */
// @func 0x06019690 DECOMPILED
#include "sh2.h"

extern void FUN_060190c0(s32 cmd, void *buf);

void FUN_06019690(u8 a, u8 b)
{
    u32 buf[2];
    u8 *p = (u8 *)buf;

    buf[0] = 0;
    buf[1] = 0;
    p[0] = 0x60;
    p[1] = a;
    p[2] = b;
    FUN_060190c0(0x40, p);
}
