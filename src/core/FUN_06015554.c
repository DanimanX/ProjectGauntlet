/* ROM 0x06015554  FUN_06015554  size=0x36 */
// @func 0x06015554 DECOMPILED
#include "sh2.h"

#define G_0601E874 (*(volatile u32 *)0x0601E874)
#define G_0601E878 (*(volatile u8  *)0x0601E878)
#define G_0601E87C (*(volatile u32 *)0x0601E87C)
#define G_0601E880 (*(volatile u8 **)0x0601E880)
#define G_0601E8B0 (*(volatile u8 **)0x0601E8B0)

void FUN_06015554(u8 *end)
{
    G_0601E87C = G_0601E874;
    G_0601E880 = (u8 *)G_0601E874;
    G_0601E878 = 1;
    while (G_0601E8B0 < end) {
        *G_0601E880 = *G_0601E8B0;
        G_0601E880++;
        G_0601E8B0 += 2;
    }
}
