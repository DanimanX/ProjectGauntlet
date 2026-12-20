/* ROM 0x0601981C  FUN_0601981c  size=0x28 */
// @func 0x0601981C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_0601981c(u32 param_1, undefined3 param_2)

{
  undefined4 local_10;
  undefined1 uStack_c;
  undefined3 uStack_b;
  
  local_10 = 0x70000000;
  uStack_c = CONCAT13(param_1,param_2);
  (*(code *)PTR_FUN_06019960)((int)DAT_0601995e,&local_10);
  return;
}
