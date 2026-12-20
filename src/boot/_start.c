/* ROM 0x06010000  _start  size=0x1A */
// @func 0x06010000 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 _start(undefined4 param_1, undefined4 param_2)

{
  undefined4 uVar1;
  
  uVar1 = (*(code *)PTR_FUN_0601001c)(param_1,param_2,0,0);
  return uVar1;
}
