/* ROM 0x06011484  FUN_06011484  size=0x2E */
// @func 0x06011484 DECOMPILED
#include "sh2.h"

#define G_0601D688 (*(volatile u8 *)0x0601D688)
#define G_0601D689 (*(volatile u8 *)0x0601D689)

extern void FUN_0601136e(void);

void FUN_06011484(void)
{
    G_0601D688 = 0;
    switch (G_0601D689) {
    case 0:
        break;
    case 1:
        FUN_0601136e();
        G_0601D689 = 2;
        break;
    case 2:
        break;
    }
}
