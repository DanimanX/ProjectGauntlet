/* ROM 0x06018FC0  FUN_06018fc0  size=0x22 */
// @func 0x06018FC0 DECOMPILED
#include "sh2.h"

extern void FUN_0601450e(u8 *buf);
#define G_0601E8EC (*(u8 **)0x0601E8ECUL)

void FUN_06018fc0(void)
{
    u8 buf[12];

    FUN_0601450e(buf);
    *(G_0601E8EC + 0x40) = buf[0];
}
