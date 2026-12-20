/* ROM 0x06012404  FUN_06012404  size=0x32 */
// @func 0x06012404 DECOMPILED
#include "sh2.h"

char *FUN_06012404(char *dst, const char *src, u32 n)
{
    char *p = dst;
    u32 i = 0;

    while (i < n && *src != '\0') {
        *p++ = *src++;
        i++;
    }
    while (i < n) {
        *p++ = '\0';
        i++;
    }
    return dst;
}
