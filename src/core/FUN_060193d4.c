/* ROM 0x060193D4  FUN_060193d4  size=0x34 */
// @func 0x060193D4 DECOMPILED
#include "sh2.h"

extern void FUN_060190c0(s32 cmd, void *buf);

void FUN_060193d4(u8 a, u8 b, u8 c, u8 d)
{
    u32 buf[2];
    u8 *p = (u8 *)buf;

    buf[0] = 0;
    buf[1] = 0;
    p[0] = 0x46;
    p[1] = b;
    p[2] = c;
    p[3] = d;
    p[4] = a;
    FUN_060190c0(0x40, p);
}
