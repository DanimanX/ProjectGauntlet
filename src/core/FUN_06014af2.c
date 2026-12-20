/* ROM 0x06014AF2  FUN_06014af2  size=0x18 */
// @func 0x06014AF2 DECOMPILED
#include "sh2.h"

#define CD_CR1 (*(volatile u16 *)0x25890018)
#define CD_CR2 (*(volatile u16 *)0x2589001C)
#define CD_CR3 (*(volatile u16 *)0x25890020)
#define CD_CR4 (*(volatile u16 *)0x25890024)

void FUN_06014af2(u16 *out)
{
    out[0] = CD_CR1;
    out[1] = CD_CR2;
    out[2] = CD_CR3;
    out[3] = CD_CR4;
}
