/* ROM 0x06012DE8  FUN_06012de8  size=0x8C */
// @func 0x06012DE8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06012de8(undefined4 param_1, int param_2)

{
  int iVar1;
  int iVar2;
  undefined4 local_c [2];
  
  if (param_2 != 0) {
    iVar1 = FUN_06013056();
    if (iVar1 == 0) {
      return *(int *)((int)DAT_06012eda + *DAT_06012ee0);
    }
    FUN_060132a2(iVar1,0,local_c);
    iVar2 = (*(code *)PTR_FUN_06012eec)(iVar1,param_2,local_c[0]);
    FUN_06013100(iVar1);
    return iVar2;
  }
  if (*(int *)(*DAT_06012ee0 + (int)DAT_06012ed8) != 0) {
    iVar1 = (*(code *)PTR_FUN_06012ee4)(0xfffffff9);
    return iVar1;
  }
  iVar1 = (*(code *)PTR_FUN_06012ee8)();
  if (iVar1 < 0) {
    iVar1 = (*(code *)PTR_FUN_06012ee4)();
    return iVar1;
  }
  return iVar1;
}
