/* ROM 0x0601622C  FUN_0601622c  size=0x1E */
// @func 0x0601622C DECOMPILED
#include "sh2.h"

struct vtable_1622c {
    void (*fn0)(void *sub, u32 a, u32 b);
    void (*fn1)(void *sub);
    void (*fn2)(void *a, void *sub);
    void (*fn3)(void *sub);
};

#define VTABLE_0601A374 ((const struct vtable_1622c *)0x0601A374)

void FUN_0601622c(u8 *obj)
{
    u8 *sub = obj + 12;
    u32 idx = *(u32 *)(sub + 28);

    VTABLE_0601A374[idx].fn1(sub);
}
