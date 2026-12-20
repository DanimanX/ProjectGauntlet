/* ROM 0x060197A2  FUN_060197a2  size=0x34 */
// @func 0x060197A2 DECOMPILED
#include "sh2.h"

extern void FUN_060190c0(s32 cmd, void *buf);

void FUN_060197a2(u8 a, u16 b, u16 c, u8 d)
{
    u32 buf[2];
    u8 *p = (u8 *)buf;

    buf[0] = 0;
    buf[1] = 0;
    p[0] = 0x66;
    p[1] = d;
    *(u16 *)(p + 2) = b;
    p[4] = a;
    *(u16 *)(p + 6) = c;
    FUN_060190c0(0x100, p);
}
