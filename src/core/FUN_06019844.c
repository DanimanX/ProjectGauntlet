/* ROM 0x06019844  FUN_06019844  size=0x28 */
// @func 0x06019844 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06019844(u32 param_1, undefined3 param_2)

{
  undefined4 local_10;
  undefined1 uStack_c;
  undefined3 uStack_b;
  
  local_10 = 0x71000000;
  uStack_c = CONCAT13(param_1,param_2);
  (*(code *)PTR_FUN_06019960)((int)DAT_0601995e,&local_10);
  return;
}
