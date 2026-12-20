/* ROM 0x0601951E  FUN_0601951e  size=0x2E */
// @func 0x0601951E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_0601951e(u32 param_1, u32 param_2, u32 param_3)

{
  undefined2 local_10;
  undefined2 uStack_e;
  undefined4 uStack_c;
  
  local_10 = CONCAT22(0x5200,param_2);
  uStack_c = (uint)param_1 << 0x18;
  uStack_c = CONCAT22(uStack_c,param_3);
  (*(code *)PTR_FUN_06019684)(0x40,&local_10);
  return;
}
