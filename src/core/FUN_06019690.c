/* ROM 0x06019690  FUN_06019690  size=0x2A */
// @func 0x06019690 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06019690(u32 param_1, u32 param_2)

{
  int local_10 [3];
  
  local_10[1] = 0;
  local_10[0] = CONCAT13(0x60,(uint3)param_1 << 0x10);
  local_10[0] = (uint)CONCAT21(local_10[0],param_2) << 8;
  (*(code *)PTR_FUN_06019814)(0x40,local_10);
  return;
}
