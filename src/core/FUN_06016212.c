/* ROM 0x06016212  FUN_06016212  size=0x1A */
// @func 0x06016212 DECOMPILED
#include "sh2.h"

struct vtable_16212 {
    void (*fn0)(void *sub, u32 a, u32 b);
    void (*fn1)(void *sub);
    void (*fn2)(void *a, void *sub);
    void (*fn3)(void *sub);
};

#define VTABLE_0601A374 ((const struct vtable_16212 *)0x0601A374)

void FUN_06016212(u8 *obj)
{
    void *sub = obj + 12;
    u32 idx = *(u32 *)((u8 *)sub + 28);

    VTABLE_0601A374[idx].fn0(sub, 0xFFFF, 0);
}
