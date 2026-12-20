/* ROM 0x0601660E  FUN_0601660e  size=0x3E */
// @func 0x0601660E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_0601660e(int param_1)

{
  int iVar1;
  undefined4 uVar2;
  int iVar3;
  
  if (*(int *)(param_1 + 0x2c) < 2) {
    iVar3 = *(int *)(*(int *)(param_1 + 0xc) + 8) - *(int *)(param_1 + 0x20);
    iVar1 = FUN_06016aa2(param_1);
    if (iVar1 <= iVar3) {
      iVar3 = FUN_06016aa2(param_1);
    }
  }
  else {
    iVar3 = *(int *)(*(int *)(param_1 + 0xc) + 8);
  }
  uVar2 = (undefined4)FUN_06016ad4(param_1,iVar3);
  *(undefined4 *)(param_1 + 0x10) = uVar2;
  return;
}
