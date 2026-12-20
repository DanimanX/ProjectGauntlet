/* ROM 0x06015A98  FUN_06015a98  size=0x12 */
// @func 0x06015A98 MATCHING
#include "sh2.h"

u32 FUN_06015a98(u32 idx, u8 *base)
{
    return (u32)base[idx * 12 + 11];
}
