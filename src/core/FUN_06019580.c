/* ROM 0x06019580  FUN_06019580  size=0x30 */
// @func 0x06019580 DECOMPILED
#include "sh2.h"

extern s32 FUN_0601490e(void);
extern s32 FUN_060190bc(s32 cmd, void *a, void *b);

s32 FUN_06019580(void *a, void *b)
{
    if ((FUN_0601490e() & 0x40) == 0) {
        return -1;
    }
    return FUN_060190bc(0, a, b);
}
