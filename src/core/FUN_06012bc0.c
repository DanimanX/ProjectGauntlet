/* ROM 0x06012BC0  FUN_06012bc0  size=0x34 */
// @func 0x06012BC0 DECOMPILED
#include "sh2.h"

s32 FUN_06012bc0(const void *s1, const void *s2, u32 n)
{
    const char *p2 = (const char *)s2;
    const char *p1 = (const char *)s1;
    u32 i;

    if (n == 0) {
        return 0;
    }
    i = 0;
    while (i < n) {
        if (*p1++ != *p2++) {
            break;
        }
        i++;
    }
    return (s32)(u8)*(p1 - 1) - (s32)(u8)*(p2 - 1);
}
