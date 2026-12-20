/* ROM 0x0601144C  FUN_0601144c  size=0x38 */
// @func 0x0601144C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_0601144c(void)

{
  byte *pbVar1;
  uint uVar2;
  
  *DAT_06011504 = 0;
  *DAT_06011500 = 0;
  pbVar1 = DAT_06011508;
  uVar2 = (uint)*DAT_06011508;
  if (uVar2 != 0) {
    if (uVar2 == 1) {
      uVar2 = FUN_0601136e();
    }
    else if (uVar2 != 2) {
      return uVar2;
    }
    *pbVar1 = 0;
  }
  return uVar2;
}
