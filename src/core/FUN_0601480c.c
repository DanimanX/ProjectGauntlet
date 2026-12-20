/* ROM 0x0601480C  FUN_0601480c  size=0x44 */
// @func 0x0601480C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_0601480c(int param_1)

{
  undefined4 local_18;
  undefined4 uStack_14;
  
  uStack_14 = 0;
  local_18 = 0x10000000;
  FUN_06014850(param_1,(int)&local_18 + 1);
  uStack_14 = CONCAT13(*(undefined1 *)(param_1 + 0x10),uStack_14);
  FUN_06014850(param_1 + 8,(int)&uStack_14 + 1);
  (*(code *)PTR_FUN_06014904)(0,&local_18);
  return;
}
