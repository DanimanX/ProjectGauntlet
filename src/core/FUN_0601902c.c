/* ROM 0x0601902C  FUN_0601902c  size=0x2A */
// @func 0x0601902C DECOMPILED
#include "sh2.h"

extern s32 FUN_06019008(void);
extern void FUN_06019024(void);

s32 FUN_0601902c(void)
{
    s32 i;

    for (i = 0; i < 24372; i++) {
        if (FUN_06019008() == 1) {
            FUN_06019024();
            return 0;
        }
    }
    return 1;
}
