/* ROM 0x0601311E  FUN_0601311e  size=0x9C */
// @func 0x0601311E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_0601311e(int param_1, int param_2, int param_3)

{
  int iVar1;
  int iVar2;
  undefined4 uVar3;
  int local_1c;
  int iStack_18;
  
  if (param_1 == 0) {
    uVar3 = 0xfffffff5;
  }
  else {
    iVar2 = *DAT_06013318 + 4 + *(int *)(param_1 + 0x28) * 0x10;
    FUN_060132a2(param_1,0,&local_1c);
    if (param_3 == 1) {
      iVar1 = (**(code **)(iVar2 + 0xc))(param_1 + 0xc);
      param_2 = param_2 + iVar1;
    }
    else if (param_3 == 2) {
      param_2 = param_2 + local_1c;
    }
    else if (param_3 != 0) {
      uVar3 = 0xfffffff3;
      goto LAB_0601317c;
    }
    if (-1 < param_2) {
      if (local_1c < param_2) {
        iVar2 = FUN_06013e5c(0xfffffff4);
        return iVar2;
      }
      iStack_18 = (**(code **)(iVar2 + 8))(param_1 + 0xc,param_2);
      iVar2 = FUN_06013e5c(0);
      if (-1 < iVar2) {
        return iStack_18;
      }
      return iVar2;
    }
    uVar3 = 0xfffffff4;
  }
LAB_0601317c:
  iVar2 = FUN_06013e5c(uVar3);
  return iVar2;
}
