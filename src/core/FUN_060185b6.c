/* ROM 0x060185B6  FUN_060185b6  size=0x20 */
// @func 0x060185B6 DECOMPILED
#include "sh2.h"

extern void FUN_060185ae(u32 mask);
extern s32 FUN_0601840c(void);

s32 FUN_060185b6(void)
{
    s32 ret;

    FUN_060185ae(0x00030000UL);
    do {
        ret = FUN_0601840c();
    } while (ret == 1);
    FUN_060185ae(0);
    return ret;
}
