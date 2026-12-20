/* ROM 0x06019936  FUN_06019936  size=0x28 */
// @func 0x06019936 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06019936(void)

{
  undefined4 local_10;
  undefined4 uStack_c;
  
  uStack_c = 0;
  local_10 = 0x75000000;
  (*(code *)PTR_FUN_06019970)((int)DAT_0601995e);
  (*(code *)PTR_FUN_06019960)((int)DAT_0601995e,&local_10);
  return;
}
