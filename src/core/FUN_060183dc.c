/* ROM 0x060183DC  FUN_060183dc  size=0x30 */
// @func 0x060183DC DECOMPILED
#include "sh2.h"

extern s32 FUN_0601948c(s32 *b, s32 *a, s32 *c);
extern void FUN_06018fc0(void);

s32 FUN_060183dc(void)
{
    s32 a;
    s32 b;
    s32 c;

    if (FUN_0601948c(&b, &a, &c) != 0) {
        return -10;
    }
    FUN_06018fc0();
    return c;
}
