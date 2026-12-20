/* ROM 0x0601136E  FUN_0601136e  size=0x22 */
// @func 0x0601136E DECOMPILED
#include "sh2.h"

extern s32 FUN_060148aa(s32 *arg);
extern void FUN_06011654(s32 code);

void FUN_0601136e(void)
{
    s32 buf[2];
    s32 ret;

    buf[0] = 3;
    ret = FUN_060148aa(buf);
    if (ret != 0) {
        FUN_06011654(ret);
    }
}
