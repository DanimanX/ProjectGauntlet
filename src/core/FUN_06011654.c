/* ROM 0x06011654  FUN_06011654  size=0x1A */
// @func 0x06011654 DECOMPILED
#include "sh2.h"

#define G_0601D68C (*(void (**)(void))0x0601D68C)
#define G_0600026C (*(void (**)(void))0x0600026C)

void FUN_06011654(void)
{
    if (G_0601D68C != 0) {
        G_0601D68C();
    }
    G_0600026C();
}
