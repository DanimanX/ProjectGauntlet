/* ROM 0x06016AFC  FUN_06016afc  size=0x16 */
// @func 0x06016AFC MATCHING
#include "sh2.h"

void FUN_06016afc(u32 *a, u32 *b)
{
    u32 k = a[14];
    if (k != 4) {
        a[2] += b[2];
    }
    b[4] = 0;
}
