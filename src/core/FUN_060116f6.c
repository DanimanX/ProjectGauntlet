/* ROM 0x060116F6  FUN_060116f6  size=0x1A */
// @func 0x060116F6 DECOMPILED
#include "sh2.h"

#define G_0601E3A4 (*(void (**)(void))0x0601E3A4)
#define G_0600026C (*(void (**)(void))0x0600026C)

void FUN_060116f6(void)
{
    if (G_0601E3A4 != 0) {
        G_0601E3A4();
    }
    G_0600026C();
}
