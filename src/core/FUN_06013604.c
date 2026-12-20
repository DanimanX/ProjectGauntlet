/* ROM 0x06013604  FUN_06013604  size=0x66 */
// @func 0x06013604 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06013604(int param_1, int param_2)

{
  int iVar1;
  undefined4 uVar2;
  int iVar3;
  
  if (param_1 == 0) {
    uVar2 = 0xfffffff5;
  }
  else {
    if (*(int *)(param_1 + 4) == 0) {
      iVar3 = *(int *)(param_1 + 0x20);
      iVar1 = FUN_060131ba(param_1);
      iVar3 = iVar3 - iVar1;
      if (iVar3 < param_2) {
        param_2 = iVar3;
      }
      FUN_06014338(param_1 + 0xc,param_2);
      *(undefined4 *)(param_1 + 4) = 2;
      *(undefined4 *)(param_1 + 8) = 1;
      FUN_06013ef0(param_1);
      FUN_06013e5c(0);
      return;
    }
    uVar2 = 0xfffffff0;
  }
  FUN_06013e5c(uVar2);
  return;
}
