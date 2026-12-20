/* ROM 0x06019BB0  FUN_06019bb0  size=0xE */
// @func 0x06019BB0 MATCHING
#include "sh2.h"

u32 FUN_06019bb0(u32 i)
{
    u32 v = *(u32 *)(i * 16 - 116);
    return v & 2;
}
