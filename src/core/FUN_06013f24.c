/* ROM 0x06013F24  FUN_06013f24  size=0x4C */
// @func 0x06013F24 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06013f24(int param_1)

{
  int iVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  
  if ((param_1 != 0) && (iVar1 = FUN_06013eac(), iVar1 != -1)) {
    iVar3 = *DAT_0601401c;
    iVar4 = iVar3 + 0x34;
    iVar2 = *(int *)(iVar3 + 0x94) + -1;
    *(int *)(iVar3 + 0x94) = iVar2;
    for (; iVar1 < iVar2; iVar1 = iVar1 + 1) {
      *(undefined4 *)(iVar1 * 4 + iVar4) = *(undefined4 *)(iVar4 + (iVar1 + 1) * 4);
    }
    *(undefined4 *)(iVar1 * 4 + iVar4) = 0;
  }
  return;
}
