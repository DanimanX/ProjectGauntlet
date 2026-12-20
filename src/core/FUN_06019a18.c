/* ROM 0x06019A18  FUN_06019a18  size=0x1E */
// @func 0x06019A18 DECOMPILED
#include "sh2.h"

void FUN_06019a18(u32 addr, u32 size)
{
    u32 p;
    u32 end;

    p = (addr & 0x1FFFFFFFUL) | 0x40000000UL;
    end = p + size - 16;
    p &= ~15UL;
    do {
        *(volatile u32 *)p = 0;
        p += 16;
    } while (p < end);
}
