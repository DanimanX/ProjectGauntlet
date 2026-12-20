/* ROM 0x0601463C  FUN_0601463c  size=0x44 */
// @func 0x0601463C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_0601463c(undefined4 param_1)

{
  int iVar1;
  uint local_1c [2];
  undefined4 local_14;
  undefined4 uStack_10;
  
  uStack_10 = 0;
  local_14 = 0x2000000;
  iVar1 = (*(code *)PTR_FUN_06014750)(0,&local_14,local_1c);
  if (iVar1 == 0) {
    iVar1 = (*(code *)PTR_FUN_06014758)(local_1c[0] & DAT_06014754,param_1);
  }
  return iVar1;
}
