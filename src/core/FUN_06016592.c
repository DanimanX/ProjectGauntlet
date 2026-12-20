/* ROM 0x06016592  FUN_06016592  size=0x76 */
// @func 0x06016592 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06016592(int param_1)

{
  int iVar1;
  int iVar2;
  
  iVar2 = *(int *)(param_1 + 0x80);
  iVar1 = *(int *)(param_1 + 0x84) - *(int *)(param_1 + 0x88);
  if (iVar1 < iVar2) {
    iVar2 = iVar1;
  }
  if (1 < *(int *)(param_1 + 0x98)) {
    if (*(int *)(param_1 + 0x78) != 0) {
      iVar2 = (*(code *)PTR_FUN_0601669c)();
    }
    FUN_06016aa2(param_1 + 0x6c);
    iVar1 = (*(code *)PTR_FUN_0601669c)();
    if (iVar1 <= iVar2) {
      iVar2 = iVar1;
    }
  }
  if (*(int *)(param_1 + 0x78) == 0) {
    iVar2 = (*(code *)PTR_FUN_060166a0)(param_1,iVar2);
    *(int *)(param_1 + 0x78) = iVar2;
    if (iVar2 != 0) {
      *(undefined4 *)(param_1 + 0x8c) = 0;
    }
  }
  return;
}
