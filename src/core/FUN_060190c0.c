/* ROM 0x060190C0  FUN_060190c0  size=0x12 */
// @func 0x060190C0 DECOMPILED
#include "sh2.h"

extern void FUN_060190d2(u32 a, u32 b, u32 *buf, s32 flag);

void FUN_060190c0(u32 a, u32 b)
{
    u32 buf[2];
    FUN_060190d2(a, b, buf, 1);
}
