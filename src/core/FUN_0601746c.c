/* ROM 0x0601746C  FUN_0601746c  size=0x18 */
// @func 0x0601746C DECOMPILED
#include "sh2.h"

extern void FUN_06017bba(u32 a);
extern void FUN_06017b60(u32 a);

void FUN_0601746c(u32 *p)
{
    FUN_06017bba(p[1]);
    FUN_06017b60(p[3]);
}
