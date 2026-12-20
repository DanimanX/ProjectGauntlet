/* ROM 0x060178F0  FUN_060178f0  size=0x28 */
// @func 0x060178F0 DECOMPILED
#include "sh2.h"

#define G_0601E8EC (*(u8 **)0x0601E8ECUL)

void FUN_060178f0(s32 flag)
{
    if (flag != 0) {
        G_0601E8EC[23] = 1;
        G_0601E8EC[24 + 23] = 1;
    } else {
        G_0601E8EC[23] = 0;
        G_0601E8EC[24 + 23] = 0;
    }
}
