/* ROM 0x06017892  FUN_06017892  size=0x28 */
// @func 0x06017892 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017892(int param_1)

{
  int iVar1;
  
  iVar1 = (*(code *)PTR_FUN_060178e4)();
  if (iVar1 < 0) {
    return 0;
  }
  *(int *)(param_1 + 0x1c) = iVar1;
  return 1;
}
