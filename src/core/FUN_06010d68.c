/* ROM 0x06010D68  FUN_06010d68  size=0x18 */
// @func 0x06010D68 DECOMPILED
#include "sh2.h"

#define G_0601D478 (*(u32 *)0x0601D478)

extern void FUN_06010c28(void);

u32 FUN_06010d68(void)
{
    if (G_0601D478 == 0) {
        FUN_06010c28();
    }
    return *(u32 *)(G_0601D478 + 4);
}
