/* ROM 0x060148AA  FUN_060148aa  size=0x2C */
// @func 0x060148AA DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060148aa(undefined4 param_1)

{
  undefined4 local_14;
  undefined4 uStack_10;
  
  uStack_10 = 0;
  local_14 = 0x11000000;
  FUN_06014850(param_1,(int)&local_14 + 1);
  (*(code *)PTR_FUN_06014904)(0,&local_14);
  return;
}
