/* ROM 0x06015AAA  FUN_06015aaa  size=0x14 */
// @func 0x06015AAA MATCHING
#include "sh2.h"

u32 FUN_06015aaa(u32 idx, u8 *base)
{
    return (u32)base[idx * 24 + 11];
}
