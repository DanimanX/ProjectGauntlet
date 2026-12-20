/* ROM 0x06015508  FUN_06015508  size=0x20 */
// @func 0x06015508 DECOMPILED
#include "sh2.h"

#define G_0601E8B0 (*(u32 *)0x0601E8B0UL)
#define G_0601E8BC (*(u8 *)0x0601E8BCUL)

void FUN_06015508(void)
{
    if (G_0601E8B0 >= 0x20100061UL) {
        if ((*(volatile u8 *)0x20100061UL & 0x20) == 0x20) {
            G_0601E8BC = 2;
        }
    }
}
