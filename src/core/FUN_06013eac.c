/* ROM 0x06013EAC  FUN_06013eac  size=0x30 */
// @func 0x06013EAC DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06013eac(int param_1)

{
  int iVar1;
  int iVar2;
  
  iVar2 = *DAT_06013ee4;
  for (iVar1 = 0;
      (iVar1 < *(int *)(iVar2 + 0x94) && (param_1 != *(int *)(iVar1 * 4 + iVar2 + 0x34)));
      iVar1 = iVar1 + 1) {
  }
  if (iVar1 == *(int *)(iVar2 + 0x94)) {
    iVar1 = -1;
  }
  return iVar1;
}
