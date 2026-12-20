/* ROM 0x06016266  FUN_06016266  size=0x1E */
// @func 0x06016266 DECOMPILED
#include "sh2.h"

struct vtable_16266 {
    void (*fn0)(void *sub, u32 a, u32 b);
    void (*fn1)(void *sub);
    void (*fn2)(void *a, void *sub);
    void (*fn3)(void *sub);
};

#define VTABLE_0601A374 ((const struct vtable_16266 *)0x0601A374)

void FUN_06016266(u8 *obj)
{
    u8 *sub = obj + 12;
    u32 idx = *(u32 *)(sub + 28);

    VTABLE_0601A374[idx].fn3(sub);
}
