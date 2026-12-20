/* ROM 0x06013386  FUN_06013386  size=0x92 */
// @func 0x06013386 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06013386(undefined4 param_1, int param_2)

{
  int iVar1;
  int iVar2;
  int iVar3;
  
  iVar1 = FUN_06013056();
  if (iVar1 == 0) {
    iVar2 = *(int *)((int)DAT_06013418 + *DAT_06013428);
  }
  else {
    iVar2 = FUN_0601311e(iVar1,param_2,0);
    if (iVar2 < 0) {
      iVar1 = FUN_06013e5c(0xfffffff1);
      return iVar1;
    }
    iVar3 = *(int *)(iVar1 + 0x1c);
    iVar2 = iVar3;
    if (iVar3 == 0) {
      iVar3 = (int)DAT_0601341a;
      iVar2 = (int)DAT_0601341c;
    }
    (*(code *)PTR_FUN_0601342c)(iVar3,*(int *)(iVar1 + 0x20) - param_2,iVar2);
    iVar2 = FUN_06013430(iVar1);
    FUN_06013100(iVar1);
    if (-1 < iVar2) {
      FUN_06013e5c(0);
    }
  }
  return iVar2;
}
