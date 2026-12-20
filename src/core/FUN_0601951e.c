/* ROM 0x0601951E  FUN_0601951e  size=0x2E */
// @func 0x0601951E DECOMPILED
#include "sh2.h"

extern void FUN_060190c0(s32 cmd, void *buf);

void FUN_0601951e(u8 a, u16 b, u16 c)
{
    u32 buf[2];
    u8 *p = (u8 *)buf;

    buf[0] = 0;
    buf[1] = 0;
    p[0] = 0x52;
    *(u16 *)(p + 2) = b;
    p[4] = a;
    *(u16 *)(p + 6) = c;
    FUN_060190c0(0x40, p);
}
