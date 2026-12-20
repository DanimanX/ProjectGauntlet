/* ROM 0x060196E8  FUN_060196e8  size=0x2E */
// @func 0x060196E8 DECOMPILED
#include "sh2.h"

extern void FUN_060190c0(s32 cmd, void *buf);

void FUN_060196e8(u8 a, u16 b, u16 c)
{
    u32 buf[2];
    u8 *p = (u8 *)buf;

    buf[0] = 0;
    buf[1] = 0;
    p[0] = 0x62;
    *(u16 *)(p + 2) = b;
    p[4] = a;
    *(u16 *)(p + 6) = c;
    FUN_060190c0(0x80, p);
}
