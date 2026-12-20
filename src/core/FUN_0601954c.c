/* ROM 0x0601954C  FUN_0601954c  size=0x34 */
// @func 0x0601954C DECOMPILED
#include "sh2.h"

extern s32 FUN_06019580(void *cmd, void *resp);

s32 FUN_0601954c(u32 *out)
{
    u32 resp[2];
    u32 cmd[2];
    s32 ret;

    cmd[0] = 0;
    cmd[1] = 0;
    ((u8 *)cmd)[0] = 0x53;
    ret = FUN_06019580(cmd, resp);
    *out = resp[0] & 0x00FFFFFF;
    return ret;
}
