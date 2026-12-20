/* ROM 0x0601624A  FUN_0601624a  size=0x1C */
// @func 0x0601624A DECOMPILED
#include "sh2.h"

struct vtable_1624a {
    void (*fn0)(void *sub, u32 a, u32 b);
    void (*fn1)(void *sub);
    void (*fn2)(void *a, void *sub);
    void (*fn3)(void *sub);
};

#define VTABLE_0601A374 ((const struct vtable_1624a *)0x0601A374)

void FUN_0601624a(void *a, u8 *b)
{
    u32 idx = *(u32 *)(b + 28);

    VTABLE_0601A374[idx].fn2(a, b + 28);
}
