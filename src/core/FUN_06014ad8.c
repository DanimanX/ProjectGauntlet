/* ROM 0x06014AD8  FUN_06014ad8  size=0x1A */
// @func 0x06014AD8 DECOMPILED
#include "sh2.h"

#define CD_CR1 (*(volatile u16 *)0x25890018)
#define CD_CR2 (*(volatile u16 *)0x2589001C)
#define CD_CR3 (*(volatile u16 *)0x25890020)
#define CD_CR4 (*(volatile u16 *)0x25890024)

void FUN_06014ad8(const u16 *in)
{
    CD_CR1 = in[0];
    CD_CR2 = in[1];
    CD_CR3 = in[2];
    CD_CR4 = in[3];
}
