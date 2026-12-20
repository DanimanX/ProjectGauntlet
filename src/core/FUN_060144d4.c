/* ROM 0x060144D4  FUN_060144d4  size=0x3A */
// @func 0x060144D4 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_060144d4(undefined4 param_1)

{
  undefined4 uVar1;
  undefined1 auStack_1c [8];
  undefined4 local_14;
  undefined4 uStack_10;
  
  uStack_10 = 0;
  local_14 = 0;
  uVar1 = (*(code *)PTR_FUN_06014628)(0,&local_14,auStack_1c,1);
  (*(code *)PTR_FUN_0601462c)(auStack_1c,param_1);
  return uVar1;
}
