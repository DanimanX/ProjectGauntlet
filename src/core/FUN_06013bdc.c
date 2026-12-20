/* ROM 0x06013BDC  FUN_06013bdc  size=0x9C */
// @func 0x06013BDC DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06013bdc(int param_1)

{
  int iVar1;
  
  if (*DAT_06013c98 == '\x01') {
    if (param_1 != 0) {
      (*(code *)PTR_FUN_06013c9c)(1);
    }
    iVar1 = (*(code *)PTR_FUN_06013ca0)();
    if (iVar1 < 0) {
      iVar1 = FUN_06013e5c(0xfffffff9);
      return iVar1;
    }
    iVar1 = *DAT_06013ca4 + (int)DAT_06013c94;
    *(undefined4 *)(iVar1 + 8) = 0;
    *(undefined4 *)(iVar1 + 0xc) = 0;
    *(undefined4 *)(iVar1 + 4) = 0;
    FUN_06012e74(0);
    if (param_1 != 0) {
      (*(code *)PTR_FUN_06013c9c)(0);
    }
    iVar1 = FUN_06012de8(*DAT_06013ca8,param_1);
  }
  else if (param_1 == 0) {
    iVar1 = (*(code *)PTR_FUN_06013ca0)();
    if (iVar1 < 0) {
      iVar1 = -7;
LAB_06013c5e:
      iVar1 = FUN_06013e5c(iVar1);
      return iVar1;
    }
  }
  else {
    iVar1 = FUN_06014110(param_1);
    if (iVar1 < 1) goto LAB_06013c5e;
  }
  FUN_06012e74(param_1);
  FUN_06013e5c(0);
  return iVar1;
}
