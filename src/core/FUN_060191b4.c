/* ROM 0x060191B4  FUN_060191b4  size=0x26 */
// @func 0x060191B4 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060191b4(u32 param_1)

{
  undefined4 local_10;
  int iStack_c;
  
  local_10 = 0x30000000;
  iStack_c = (uint)param_1 << 0x18;
  (*(code *)PTR_FUN_06019250)(0x40,&local_10);
  return;
}
