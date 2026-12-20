/* ROM 0x0601136E  FUN_0601136e  size=0x22 */
// @func 0x0601136E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_0601136e(void)

{
  int iVar1;
  undefined4 uVar2;
  undefined4 local_c [3];
  
  local_c[0] = 3;
  iVar1 = (*(code *)PTR_FUN_060113cc)(local_c);
  uVar2 = 0;
  if (iVar1 != 0) {
    uVar2 = FUN_06011654();
  }
  return uVar2;
}
