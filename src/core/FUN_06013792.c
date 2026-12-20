/* ROM 0x06013792  FUN_06013792  size=0x2A */
// @func 0x06013792 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06013792(int param_1)

{
  int iVar1;
  
  if ((*(int *)(param_1 + 0x28) == 0) && (iVar1 = (*(code *)PTR_FUN_0601384c)(), iVar1 == 2)) {
    *(undefined4 *)(param_1 + 8) = 1;
  }
  return *(undefined4 *)(param_1 + 8);
}
