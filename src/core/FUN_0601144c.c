/* ROM 0x0601144C  FUN_0601144c  size=0x38 */
// @func 0x0601144C DECOMPILED
#include "sh2.h"

#define G_0601D684 (*(volatile u32 *)0x0601D684)
#define G_0601D688 (*(volatile u8  *)0x0601D688)
#define G_0601D689 (*(volatile u8  *)0x0601D689)

extern void FUN_0601136e(void);

void FUN_0601144c(void)
{
    G_0601D688 = 0;
    G_0601D684 = 0;
    switch (G_0601D689) {
    case 0:
        break;
    case 1:
        FUN_0601136e();
        G_0601D689 = 0;
        break;
    case 2:
        G_0601D689 = 0;
        break;
    }
}
