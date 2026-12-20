/* ROM 0x06012C7C  FUN_06012c7c  size=0x1A */
// @func 0x06012C7C DECOMPILED
#include "sh2.h"

#define SH2_DVSR   (*(volatile s32 *)0xFFFFFF00)
#define SH2_DVDNT  (*(volatile s32 *)0xFFFFFF04)
#define SH2_DVCR   (*(volatile s32 *)0xFFFFFF08)
#define SH2_DVDNTH (*(volatile s32 *)0xFFFFFF10)

/* SH-2 runtime helper: signed 32-bit modulo via hardware divider.
 * Original ABI: r0 = divisor, r1 = dividend -> r0 = remainder. */
s32 FUN_06012c7c(s32 divisor, s32 dividend)
{
    SH2_DVSR = divisor;
    SH2_DVCR = 0;
    SH2_DVDNT = dividend;
    return SH2_DVDNTH;
}
