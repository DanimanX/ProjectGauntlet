/* ROM 0x06011484  FUN_06011484  size=0x2E */
// @func 0x06011484 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06011484(void)

{
  uint uVar1;
  
  *DAT_06011504 = 0;
  uVar1 = (uint)*DAT_06011508;
  if ((uVar1 != 0) && (uVar1 == 1)) {
    uVar1 = FUN_0601136e();
    *DAT_06011508 = 2;
  }
  return uVar1;
}
