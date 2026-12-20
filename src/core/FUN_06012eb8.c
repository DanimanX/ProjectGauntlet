/* ROM 0x06012EB8  FUN_06012eb8  size=0x5C */
// @func 0x06012EB8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06012eb8(undefined4 param_1)

{
  int iVar1;
  int iVar2;
  undefined4 uVar3;
  int *piVar4;
  
  piVar4 = (int *)(*DAT_06012ee0 + (int)DAT_06012edc);
  if ((piVar4[2] == 0) || (*piVar4 != 1)) {
    uVar3 = 0xfffffff8;
  }
  else {
    iVar1 = (*(code *)PTR_FUN_06012ff0)(piVar4[2],param_1,piVar4[1]);
    if (-1 < iVar1) {
      iVar2 = (*(code *)PTR_FUN_06012ff4)(0);
      if (iVar2 < 0) {
        return iVar2;
      }
      return iVar1;
    }
    uVar3 = 0xfffffff7;
  }
  iVar1 = (*(code *)PTR_FUN_06012ff4)(uVar3);
  return iVar1;
}
