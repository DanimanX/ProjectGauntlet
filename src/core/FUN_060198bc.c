/* ROM 0x060198BC  FUN_060198bc  size=0x50 */
// @func 0x060198BC DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_060198bc(uint3 param_1, undefined4 param_2)

{
  int iVar1;
  uint local_20 [2];
  undefined4 local_18;
  uint uStack_14;
  
  local_18 = 0x73000000;
  uStack_14 = (uint)param_1;
  iVar1 = (*(code *)PTR_FUN_06019964)(0,&local_18,local_20);
  if (iVar1 == 0) {
    iVar1 = (*(code *)PTR_FUN_0601996c)(local_20[0] & DAT_06019968,param_2);
  }
  return iVar1;
}
