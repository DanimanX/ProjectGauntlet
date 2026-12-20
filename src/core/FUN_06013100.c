/* ROM 0x06013100  FUN_06013100  size=0x1E */
// @func 0x06013100 DECOMPILED
#include "sh2.h"

extern void FUN_06013de8(void *p, s32 flag);
extern void FUN_060143d4(void *p);
extern void FUN_06013e5c(s32 a);

void FUN_06013100(void *p)
{
    if (p != 0) {
        FUN_06013de8(p, 1);
        FUN_060143d4(p);
    }
    FUN_06013e5c(0);
}
