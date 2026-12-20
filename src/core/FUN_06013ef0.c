/* ROM 0x06013EF0  FUN_06013ef0  size=0x34 */
// @func 0x06013EF0 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06013ef0(undefined4 param_1)

{
  int iVar1;
  int iVar2;
  
  iVar1 = FUN_06013eac();
  if (iVar1 == -1) {
    iVar2 = *DAT_0601401c;
    iVar1 = 0x60;
    *(undefined4 *)(*(int *)(iVar2 + 0x94) * 4 + iVar2 + 0x34) = param_1;
    *(int *)(iVar2 + 0x94) = *(int *)(iVar2 + 0x94) + 1;
  }
  return iVar1;
}
