/* ROM 0x06017C3A  FUN_06017c3a  size=0x26 */
// @func 0x06017C3A DECOMPILED
#include "sh2.h"

extern void FUN_06014680(u32 idx, u8 *out);

u32 FUN_06017c3a(void)
{
    u8 buf[4];

    FUN_06014680(0, buf);
    FUN_06014680((u32)buf[0], buf);
    return (*(u32 *)buf) & 0x00FFFFFFUL;
}
