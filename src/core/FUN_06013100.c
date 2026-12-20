/* ROM 0x06013100  FUN_06013100  size=0x1E */
// @func 0x06013100 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06013100(int param_1)

{
  if (param_1 != 0) {
    FUN_06013de8(param_1,1);
    (*(code *)PTR_FUN_06013314)(param_1);
  }
  FUN_06013e5c(0);
  return;
}
