/* ROM 0x0601757C  FUN_0601757c  size=0x18 */
// @func 0x0601757C DECOMPILED
#include "sh2.h"

extern void FUN_06017f60(u32 a, s32 b, s32 c);
extern void FUN_060185b6(void);

void FUN_0601757c(u32 *p)
{
    FUN_06017f60(p[1], 0, -1);
    FUN_060185b6();
}
